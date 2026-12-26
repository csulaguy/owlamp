/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* player.c - decode thread -> ring -> output thread -> sound, always 44.1 kHz stereo.
   The sound goes to MMPM/2 (mmpm.c). If that can't be opened it goes to the OwlWave driver (OWLMW$),
   and without that the song plays silently in real time, so the program still works.
   Lock order: dec_, then out_. Everything called from ui.c runs on the PM thread. */
#define INCL_DOS
#define INCL_DOSERRORS
#include <os2.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "input.h"
#include "mmpm.h"
#include "ui.h"
#include "player.h"

#define OUTRATE 44100L
#define RING 65536		/* frames, about 1.5 s; a power of two */
#define CHUNK 1024
#define KEEP (NBUF * BUFFRAMES)	/* played frames that stay in the ring, so that a pause can go back to them */

static short *ring;
static volatile unsigned long rd, wr;		/* frames, never wrapped; wr - rd are waiting */
static HMTX dec_, out_;
static HEV room, work;
static volatile int state = ST_STOP, eof, ended, quitting;
static volatile long base_ms;
static volatile unsigned long played;		/* frames given to the device since base_ms */
static volatile int gl = 256, gr = 256;
static HFILE dev;
static int have_dev;
static short *obuf;				/* tiled memory, for the 16-bit driver */
static short wave[2048];
static volatile unsigned wavep;
void (*player_ended)(void);
void (*player_nosound)(void);
int player_direct;			/* 1 = leave MMPM/2 alone, straight to OWLMW$ */

/* MMPM/2 reads ahead, so what is heard is a few buffers behind what is filled. What each one holds: */
static struct { unsigned long seq; unsigned gen; long ms; unsigned long rd, played; short wave[BUFFRAMES / 2]; } about[NBUF];
static unsigned long seq, lastreal;		/* buffers filled so far; the last one with music in it */
static volatile unsigned gen;			/* goes up when the song or the place in it changes */
static volatile long heard_ms;
static int hungry;				/* silence until the ring has a little in it */
static volatile int have_mm, trymm, trydev, outdone;

/* ------------------------------------------------------------------ equalizer */
struct biq { float b0, b1, b2, a1, a2, x1[2], x2[2], y1[2], y2[2]; };
static struct biq bq[10];
static volatile int nbq, eqon;
static float pre = 1;

void play_eq(int on, const int *db)
{
	static const float hz[10] = { 60, 170, 310, 600, 1000, 3000, 6000, 12000, 14000, 16000 };
	int i, n = 0;
	DosRequestMutexSem(out_, SEM_INDEFINITE_WAIT);
	for (i = 0; i < 10; i++) {
		double A, w, al, a0;
		if (!db[i + 1]) continue;	/* a flat band costs nothing */
		A = pow(10, db[i + 1] / 400.0); w = 2 * 3.14159265358979 * hz[i] / OUTRATE; al = sin(w) / (2 * 1.1);
		a0 = 1 + al / A;
		memset(&bq[n], 0, sizeof bq[n]);
		bq[n].b0 = (float)((1 + al * A) / a0); bq[n].b1 = bq[n].a1 = (float)(-2 * cos(w) / a0);
		bq[n].b2 = (float)((1 - al * A) / a0); bq[n].a2 = (float)((1 - al / A) / a0);
		n++;
	}
	pre = (float)pow(10, db[0] / 200.0);
	nbq = n; eqon = on && (n || db[0]);
	DosReleaseMutexSem(out_);
}

static void equalize(short *p, int n)
{
	static float f[CHUNK];
	int c, i, k;
	for (c = 0; c < 2; c++) {
		for (i = 0; i < n; i++) f[i] = p[2 * i + c] * pre;
		for (k = 0; k < nbq; k++) {
			struct biq *q = &bq[k];
			float x1 = q->x1[c], x2 = q->x2[c], y1 = q->y1[c], y2 = q->y2[c];
			float b0 = q->b0, b1 = q->b1, b2 = q->b2, a1 = q->a1, a2 = q->a2;
			for (i = 0; i < n; i++) {
				float x = f[i], y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
				x2 = x1; x1 = x; y2 = y1; y1 = y; f[i] = y;
			}
			if (y1 < 1e-15f && y1 > -1e-15f) y1 = y2 = 0;	/* denormals are slow */
			q->x1[c] = x1; q->x2[c] = x2; q->y1[c] = y1; q->y2[c] = y2;
		}
		for (i = 0; i < n; i++) p[2 * i + c] = (short)(f[i] > 32767 ? 32767 : f[i] < -32768 ? -32768 : f[i]);
	}
}

/* ------------------------------------------------------------------ the device */
static void dev_open(void)
{
	ULONG act;
	if (have_dev) return;
	/* opening it starts the DSP */
	have_dev = DosOpen("OWLMW$", &dev, &act, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) == 0;
}
static void dev_close(void) { if (have_dev) DosClose(dev); have_dev = 0; }
const char *player_output(void) { return mm_isopen() ? "MMPM/2" : have_dev ? "the OwlWave driver" : 0; }

static void output(int n)	/* n frames of obuf; returns when the device has taken them */
{
	static unsigned long due;
	unsigned long t;
	ULONG got, off = 0, len = n * 4;
	if (have_dev) {
		while (off < len && !quitting) {
			if (DosWrite(dev, (char *)obuf + off, len - off, &got)) { off = len; break; }
			off += got;
			if (off < len) DosSleep(1);	/* ring full */
		}
		return;
	}
	DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &t, sizeof t);
	if (t - due > 500 && due - t > 500) due = t;
	due += n * 1000UL / OUTRATE;
	if ((long)(due - t) > 0) DosSleep(due - t);
}

static long play_pos_fed(void) { return base_ms + (long)((double)played * 1000 / OUTRATE); }

/* ------------------------------------------------------------------ threads */
static int fill(void)	/* decode some; 1 = did something. dec_ is held */
{
	static short in[2 * 1152];
	static short last[2];
	static double frac;
	int n, i;
	if (state == ST_STOP || eof || RING - (wr - rd) < KEEP) return 0;
	n = in_read(in, 1152);
	if (n <= 0) { eof = 1; return 1; }
	if (played == 0 && wr == rd) { frac = 0; last[0] = in[0]; last[1] = in[1]; }
	if (in_info.rate == OUTRATE) {
		for (i = 0; i < n; i++) { short *o = ring + 2 * ((wr + i) & (RING - 1)); o[0] = in[2 * i]; o[1] = in[2 * i + 1]; }
		wr += n;
	} else {	/* straight lines between samples; frac = place between last and in[0] */
		double step = (double)in_info.rate / OUTRATE;
		unsigned long w = wr;
		while (frac < n) {
			int k = (int)frac, f = (int)((frac - k) * 256);
			const short *a = k ? in + 2 * (k - 1) : last, *b = in + 2 * k;
			short *o = ring + 2 * (w & (RING - 1));
			o[0] = (short)(a[0] + ((b[0] - a[0]) * f >> 8)); o[1] = (short)(a[1] + ((b[1] - a[1]) * f >> 8));
			w++; frac += step;
			if (w - rd >= RING - 8) break;
		}
		frac -= n; if (frac < 0) frac = 0;
		last[0] = in[2 * n - 2]; last[1] = in[2 * n - 1];
		wr = w;
	}
	return 1;
}

static void dec_thread(void *x)
{
	ULONG c;
	int did;
	(void)x;
	while (!quitting) {
		DosRequestMutexSem(dec_, SEM_INDEFINITE_WAIT);
		did = fill();
		DosReleaseMutexSem(dec_);
		if (did) { DosPostEventSem(work); continue; }
		DosWaitEventSem(room, 200);
		DosResetEventSem(room, &c);
	}
}

static int take(short *o, int max, short *w)	/* music out of the ring, ready to be heard. out_ is held */
{
	unsigned long have = wr - rd;
	int i, n = have < (unsigned long)max ? (int)have : max;
	for (i = 0; i < n; i++) { const short *s = ring + 2 * ((rd + i) & (RING - 1)); o[2 * i] = s[0]; o[2 * i + 1] = s[1]; }
	rd += n; played += n;
	if (eqon) equalize(o, n);
	for (i = 0; i < n; i += 2) {
		short v = (short)((o[2 * i] + o[2 * i + 1]) >> 1);
		if (w) w[i / 2] = v; else { wave[wavep & 2047] = v; wavep++; }
	}
	if (gl != 256 || gr != 256) for (i = 0; i < n; i++) { o[2 * i] = (short)(o[2 * i] * gl >> 8); o[2 * i + 1] = (short)(o[2 * i + 1] * gr >> 8); }
	return n;
}

/* MMPM/2 wants buffer b filled. While paused, or when the decoder is late, it gets silence. */
static void mmfill(short *buf, int b)
{
	int n = 0;
	DosRequestMutexSem(out_, SEM_INDEFINITE_WAIT);
	about[b].seq = ++seq; about[b].gen = gen; about[b].rd = rd; about[b].played = played;
	memset(about[b].wave, 0, sizeof about[b].wave);
	if (state == ST_PLAY) {
		unsigned long have = wr - rd;
		about[b].ms = play_pos_fed();
		if (hungry && (have >= 6 * CHUNK || eof)) hungry = 0;
		if (!hungry) {
			if (have) { n = take(buf, BUFFRAMES, about[b].wave); lastreal = seq; }
			else if (!eof) hungry = 1;
		}
	} else about[b].ms = play_pos_fed();
	if (n < BUFFRAMES) memset(buf + 2 * n, 0, (BUFFRAMES - n) * 4);
	DosReleaseMutexSem(out_);
	DosPostEventSem(room);
}

static void mmheard(int h)
{
	int i, over = 0;
	DosRequestMutexSem(out_, SEM_INDEFINITE_WAIT);
	if (about[h].gen == gen) {
		heard_ms = about[h].ms; 
		if (state == ST_PLAY && eof && wr == rd && !ended && about[h].seq > lastreal) over = ended = 1;
	}
	for (i = 0; i < BUFFRAMES / 2; i++) wave[(wavep + i) & 2047] = about[h].wave[i];
	wavep += BUFFRAMES / 2;
	DosReleaseMutexSem(out_);
	if (over && player_ended) player_ended();
}

static void out_thread(void *x)
{
	ULONG c;
	int n;
	(void)x;
	DosSetPriority(PRTYS_THREAD, PRTYC_TIMECRITICAL, 0, 0);
	have_mm = !player_direct && mm_init(mmfill, mmheard) == 0;
	while (!quitting) {
		if (mm_isopen()) {
			if (state != ST_STOP) goto idle;
			mm_close(); continue;
		}
		if (have_mm && trymm && state == ST_PLAY) {
			if (!eof && wr - rd < STARTBUFS * CHUNK) goto idle;
			trymm = hungry = 0;
			if (mm_open() == 0) continue;
		}
		n = 0;
		DosRequestMutexSem(out_, SEM_INDEFINITE_WAIT);
		if (state == ST_PLAY) {
			unsigned long have = wr - rd;
			if (trydev) { trydev = 0; dev_open(); if (!have_dev && player_nosound) player_nosound(); }
			if (!have && eof && !ended) { ended = 1; DosReleaseMutexSem(out_); if (player_ended) player_ended(); continue; }
			/* after a start or a gap wait for a little to build up */
			if (have >= CHUNK || (have && eof)) n = take(obuf, CHUNK, 0);
		}
		DosReleaseMutexSem(out_);
		if (n) { DosPostEventSem(room); output(n); continue; }
idle:
		DosWaitEventSem(work, 100);
		DosResetEventSem(work, &c);
	}
	if (!player_direct) mm_exit();
	outdone = 1;
}

/* ------------------------------------------------------------------ what ui.c calls */
static void both(void) { DosRequestMutexSem(dec_, SEM_INDEFINITE_WAIT); DosRequestMutexSem(out_, SEM_INDEFINITE_WAIT); }
static void restart(long ms) { rd = wr = 0; played = 0; base_ms = heard_ms = ms; eof = ended = 0; hungry = 1; gen++; mm_hush(); }
static void unboth(void) { DosReleaseMutexSem(out_); DosReleaseMutexSem(dec_); DosPostEventSem(room); DosPostEventSem(work); }

int play_open(const char *path)
{
	int rc;
	both();
	rc = in_open(path);
	restart(0);
	trymm = 1; trydev = !have_dev;
	state = rc ? ST_STOP : ST_PLAY;
	unboth();
	return rc;
}
void play_pause(int on)
{
	int b;
	both();
	if (state == ST_PLAY && on && (b = mm_hush()) >= 0) {	/* take back what MMPM/2 has not taken yet */
		int i;
		rd = about[b].rd; played = about[b].played;
		for (i = 0; i < MARGIN; i++) {
			int k = (b + i) % NBUF;
			about[k].ms = play_pos_fed(); memset(about[k].wave, 0, sizeof about[k].wave);
		}
	}
	if (state != ST_STOP) state = on ? ST_PAUSE : ST_PLAY;
	unboth();
}
void play_stop(void)
{
	both();
	state = ST_STOP; in_close(); restart(0);
	unboth();
	DosSleep(35);			/* the output thread may be inside a write */
	both(); dev_close(); unboth();
}
void play_seek(long ms)
{
	both();
	if (state != ST_STOP) { in_seek(ms); restart(ms); }
	unboth();
}
void play_volume(int vol, int bal)
{
	int v = vol * vol * 256 / 10000;	/* quieter steps at the quiet end */
	gl = bal > 0 ? v * (100 - bal) / 100 : v;
	gr = bal < 0 ? v * (100 + bal) / 100 : v;
}
int  play_state(void) { return state; }
long play_pos(void) { return state == ST_STOP ? 0 : mm_isopen() ? heard_ms : play_pos_fed(); }
long play_len(void) { return state == ST_STOP ? 0 : in_info.ms; }
void play_format(int *kbps, int *khz, int *ch) { *kbps = in_info.kbps; *khz = (int)(in_info.rate / 1000); *ch = in_info.ch; }
int  play_wave(short *m, int n)
{
	unsigned p = wavep - n;
	int i;
	for (i = 0; i < n; i++) m[i] = wave[(p + i) & 2047];
	return 1;
}

int player_init(void)
{
	if (!(ring = calloc(RING, 4))) return -1;
	if (DosAllocMem((PPVOID)&obuf, CHUNK * 4, PAG_COMMIT | PAG_READ | PAG_WRITE | OBJ_TILE)) return -1;
	if (DosCreateMutexSem(0, &dec_, 0, 0) || DosCreateMutexSem(0, &out_, 0, 0) || DosCreateEventSem(0, &room, 0, 0) || DosCreateEventSem(0, &work, 0, 0)) return -1;
	if (_beginthread(dec_thread, 0, 131072, 0) == -1 || _beginthread(out_thread, 0, 32768, 0) == -1) return -1;
	return 0;
}
void player_exit(void) { int i; play_stop(); quitting = 1; DosPostEventSem(work); DosPostEventSem(room); for (i = 0; i < 100 && !outdone; i++) DosSleep(30); }
