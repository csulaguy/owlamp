/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* input.c - see input.h. One song at a time; in_probe() uses its own state. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef WAV_ONLY
#include "libmad/mad.h"
#endif
#include "input.h"

struct ininfo in_info;

/* ------------------------------------------------------------------ finding out about a file */
struct layout {			/* where the audio is, and how time maps to it */
	int wav;
	long start, bytes;	/* audio data */
	long rate, ms;
	int ch, bits, kbps, vbr;
	int toc_ok;
	unsigned char toc[100];
};

static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned long le32(const unsigned char *p) { return p[0] | p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24; }
static unsigned le16(const unsigned char *p) { return p[0] | p[1] << 8; }

struct mpeghdr { int ver, layer, kbps, ch, spf, len; long rate; };	/* ver: 0 = MPEG 1, 1 = 2, 2 = 2.5 */

static int mpeg_header(const unsigned char *p, struct mpeghdr *h)
{
	static const short br[5][15] = {
		{ 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 },
		{ 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },
		{ 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },
		{ 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 },
		{ 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 } };
	static const long sr[3] = { 44100, 48000, 32000 };
	int v, b, s, pad;
	if (p[0] != 0xff || (p[1] & 0xe0) != 0xe0) return 0;
	v = p[1] >> 3 & 3; h->layer = 4 - (p[1] >> 1 & 3);
	b = p[2] >> 4; s = p[2] >> 2 & 3; pad = p[2] >> 1 & 1;
	if (v == 1 || h->layer == 4 || b == 0 || b == 15 || s == 3) return 0;
	h->ver = v == 3 ? 0 : v == 2 ? 1 : 2;
	h->rate = sr[s] >> h->ver;
	h->kbps = br[h->ver ? (h->layer == 1 ? 3 : 4) : h->layer - 1][b];
	h->ch = (p[3] >> 6) == 3 ? 1 : 2;
	h->spf = h->layer == 1 ? 384 : h->layer == 3 && h->ver ? 576 : 1152;
	h->len = h->layer == 1 ? (int)(12 * h->kbps * 1000L / h->rate + pad) * 4
			       : (int)(h->spf / 8 * h->kbps * 1000L / h->rate) + pad;
	return 1;
}

/* the first header that is followed by another one like it */
static int find_frame(const unsigned char *b, int n, struct mpeghdr *h)
{
	int i;
	struct mpeghdr g;
	for (i = 0; i + 4 <= n; i++) {
		if (!mpeg_header(b + i, h)) continue;
		if (i + h->len + 4 > n) return n - i > 1500 ? -1 : i;
		if (mpeg_header(b + i + h->len, &g) && g.rate == h->rate && g.layer == h->layer) return i;
	}
	return -1;
}

static int find_layout(FILE *f, struct layout *l)
{
	static unsigned char *b;	/* only ever used under the caller's lock */
	unsigned char own[12];
	struct mpeghdr h;
	const unsigned char *x;
	long size, off = 0;
	int n, i;
	memset(l, 0, sizeof *l);
	l->ms = -1;
	fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
	if (fread(own, 1, 12, f) != 12) return -1;
	if (!memcmp(own, "RIFF", 4) && !memcmp(own + 8, "WAVE", 4)) {
		unsigned char c[8], fm[16];
		off = 12;
		while (fseek(f, off, SEEK_SET) == 0 && fread(c, 1, 8, f) == 8) {
			long len = (long)le32(c + 4);
			if (len < 0) return -1;
			if (!memcmp(c, "fmt ", 4)) {
				if (fread(fm, 1, 16, f) != 16) return -1;
				l->ch = le16(fm + 2); l->rate = (long)le32(fm + 4); l->bits = le16(fm + 14);
				if (le16(fm) == 0x55) { l->wav = 2; }
				else if (le16(fm) != 1 || (l->bits != 8 && l->bits != 16) || l->ch < 1 || l->ch > 2 || l->rate < 1000) return -1;
				else l->wav = 1;
			} else if (!memcmp(c, "data", 4)) {
				if (!l->wav) return -1;
				l->start = off + 8;
				l->bytes = len < size - l->start ? len : size - l->start;
				if (l->wav == 2) { off = l->start; size = l->start + l->bytes; l->wav = 0; goto mpeg; }
				l->kbps = (int)(l->rate * l->ch * l->bits / 1000);
				l->ms = (long)((double)l->bytes * 1000 / (l->rate * l->ch * l->bits / 8));
				return 0;
			}
			off += 8 + len + (len & 1);
		}
		return -1;
	}
	if (!memcmp(own, "ID3", 3)) off = 10 + ((long)own[6] << 21 | (long)own[7] << 14 | own[8] << 7 | own[9]);
mpeg:
#ifdef WAV_ONLY
	return -1;
#endif
	if (!b && !(b = malloc(16384))) return -1;
	fseek(f, off, SEEK_SET);
	n = fread(b, 1, 16384, f);
	i = find_frame(b, n, &h);
	if (i < 0) return -1;
	l->start = off + i; l->bytes = size - l->start;
	if (l->bytes > 128) {
		unsigned char t[3];
		fseek(f, size - 128, SEEK_SET);
		if (fread(t, 1, 3, f) == 3 && !memcmp(t, "TAG", 3)) l->bytes -= 128;
	}
	l->rate = h.rate; l->ch = h.ch; l->kbps = h.kbps;
	x = b + i + 4 + (h.ver ? (h.ch == 1 ? 9 : 17) : (h.ch == 1 ? 17 : 32));
	if (h.layer == 3 && x + 120 < b + n && (!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4))) {
		unsigned long fl = be32(x + 4), fr = 0;
		l->vbr = x[0] == 'X';
		x += 8;
		if (fl & 1) { fr = be32(x); x += 4; }
		if (fl & 2) x += 4;
		if (fl & 4) { memcpy(l->toc, x, 100); l->toc_ok = 1; }
		if (fr) {
			l->ms = (long)((double)fr * h.spf * 1000 / h.rate);
			if (l->ms > 0) l->kbps = (int)((double)l->bytes * 8 / l->ms + 0.5);
		}
	}
	if (l->ms < 0 && h.kbps) l->ms = (long)((double)l->bytes * 8 / h.kbps);
	return 0;
}

/* ------------------------------------------------------------------ titles */
static void trim(char *s) { int n = strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0; }

static void id3text(const unsigned char *p, long n, char *out, int len)	/* ISO 8859-1 out */
{
	int enc, o = 0, be = 0;
	if (n < 1) return;
	enc = *p++; n--;
	if (enc == 1 || enc == 2) {
		be = enc == 2;
		if (n >= 2 && p[0] == 0xff && p[1] == 0xfe) { p += 2; n -= 2; }
		else if (n >= 2 && p[0] == 0xfe && p[1] == 0xff) { be = 1; p += 2; n -= 2; }
		for (; n >= 2 && o < len - 1; p += 2, n -= 2) {
			unsigned c = be ? p[0] << 8 | p[1] : p[1] << 8 | p[0];
			if (!c) break;
			out[o++] = (char)(c < 256 ? c : '?');
		}
	} else for (; n > 0 && *p && o < len - 1; p++, n--) {
		unsigned c = *p;
		if (enc == 3 && c >= 0xc2 && c <= 0xc3 && n > 1) { c = (c & 3) << 6 | (p[1] & 0x3f); p++; n--; }
		out[o++] = (char)c;
	}
	out[o] = 0;
	trim(out);
}

static void find_title(FILE *f, char *title, int tlen)
{
	unsigned char h[10], t[128], v[260];
	char ar[128], ti[128];
	ar[0] = ti[0] = title[0] = 0;
	fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 10, f) == 10 && !memcmp(h, "ID3", 3) && h[3] >= 2 && h[3] <= 4) {
		long end = 10 + ((long)h[6] << 21 | (long)h[7] << 14 | h[8] << 7 | h[9]), at = 10;
		int old = h[3] == 2, hl = old ? 6 : 10;
		while (at + hl < end && fseek(f, at, SEEK_SET) == 0 && (long)fread(v, 1, hl, f) == hl && v[0] >= 'A') {
			long n = old ? (long)v[3] << 16 | v[4] << 8 | v[5]
				 : h[3] == 4 ? (long)v[4] << 21 | (long)v[5] << 14 | v[6] << 7 | v[7] : (long)be32(v + 4);
			int which = !memcmp(v, old ? "TT2" : "TIT2", old ? 3 : 4) ? 1 : !memcmp(v, old ? "TP1" : "TPE1", old ? 3 : 4) ? 2 : 0;
			if (n <= 0 || n > end) break;
			if (which) {
				int g = fread(v, 1, n < 260 ? n : 260, f);
				id3text(v, g, which == 1 ? ti : ar, 128);
				if (ti[0] && ar[0]) break;
			}
			at += hl + n;
		}
	}
	if (!ti[0] && fseek(f, -128, SEEK_END) == 0 && fread(t, 1, 128, f) == 128 && !memcmp(t, "TAG", 3)) {
		memcpy(ti, t + 3, 30); ti[30] = 0; trim(ti);
		memcpy(ar, t + 33, 30); ar[30] = 0; trim(ar);
	}
	if (!ti[0]) return;
	if (ar[0]) { strncpy(title, ar, tlen - 1); title[tlen - 1] = 0; strncat(title, " - ", tlen - 1 - strlen(title)); }
	strncat(title, ti, tlen - 1 - strlen(title));
}

int in_probe(const char *path, long *ms, char *title, int tlen)
{
	struct layout l;
	FILE *f = fopen(path, "rb");
	int rc;
	*ms = -1; if (tlen) title[0] = 0;
	if (!f) return -1;
	rc = find_layout(f, &l);
	if (!rc) { *ms = l.ms; if (tlen && !l.wav) find_title(f, title, tlen); }
	fclose(f);
	return rc;
}

/* ------------------------------------------------------------------ decoding */
#define INBUF 16384
static FILE *in;
static struct layout L;
static long wleft;
#ifndef WAV_ONLY
static unsigned char ibuf[INBUF + MAD_BUFFER_GUARD];
static struct mad_stream ms_;
static struct mad_frame mf;
static struct mad_synth sy;
static int mad_up, eof, have, used, skip;

static void mad_up_(void) { mad_stream_init(&ms_); mad_frame_init(&mf); mad_synth_init(&sy); mad_up = 1; }
static void mad_down(void) { if (mad_up) { mad_synth_finish(&sy); mad_frame_finish(&mf); mad_stream_finish(&ms_); mad_up = 0; } }
#else
static void mad_down(void) { }
#endif

void in_close(void)
{
	mad_down();
	if (in) fclose(in);
	in = 0;
}

int in_open(const char *path)
{
	in_close();
	if (!(in = fopen(path, "rb"))) return -1;
	if (find_layout(in, &L)) { in_close(); return -1; }
	in_info.rate = L.rate; in_info.ch = L.ch; in_info.kbps = L.kbps; in_info.ms = L.ms; in_info.vbr = L.vbr;
	in_seek(0);
	return 0;
}

void in_seek(long ms)
{
	long off = 0;
	if (!in) return;
	if (ms < 0) ms = 0;
	if (L.ms > 0 && ms > L.ms) ms = L.ms;
	if (L.wav) {
		int fb = L.ch * L.bits / 8;
		off = (long)((double)ms * L.rate / 1000) * fb;
		if (off > L.bytes) off = L.bytes;
		fseek(in, L.start + off, SEEK_SET);
		wleft = L.bytes - off;
		return;
	}
#ifndef WAV_ONLY
	if (ms > 0 && L.ms > 0) {
		double p = (double)ms / L.ms;
		if (L.toc_ok) {
			int i = (int)(p * 100);
			double a, b;
			if (i > 99) i = 99;
			a = L.toc[i]; b = i < 99 ? L.toc[i + 1] : 256;
			p = (a + (b - a) * (p * 100 - i)) / 256;
		}
		off = (long)(p * L.bytes);
	}
	fseek(in, L.start + off, SEEK_SET);
	wleft = L.bytes - off;
	mad_down(); mad_up_();
	eof = have = used = 0;
	skip = off ? 2 : 0;		/* the first frames lack their bit reservoir */
#endif
}

#ifndef WAV_ONLY
/* one more decoded frame into sy.pcm; 0 at the end */
static int next_frame(void)
{
	for (;;) {
		if (!ms_.buffer || ms_.error == MAD_ERROR_BUFLEN) {
			int rest = 0, n;
			if (eof) return 0;
			if (ms_.next_frame) { rest = ms_.bufend - ms_.next_frame; memmove(ibuf, ms_.next_frame, rest); }
			n = INBUF - rest;
			if ((long)n > wleft) n = (int)wleft;
			n = n > 0 ? (int)fread(ibuf + rest, 1, n, in) : 0;
			wleft -= n;
			if (n <= 0) { memset(ibuf + rest, 0, MAD_BUFFER_GUARD); n = MAD_BUFFER_GUARD; eof = 1; }
			mad_stream_buffer(&ms_, ibuf, rest + n);
			ms_.error = MAD_ERROR_NONE;
		}
		if (mad_frame_decode(&mf, &ms_)) {
			if (ms_.error == MAD_ERROR_BUFLEN) continue;
			if (MAD_RECOVERABLE(ms_.error)) continue;
			return 0;
		}
		mad_synth_frame(&sy, &mf);
		if (skip) { skip--; continue; }
		if (L.vbr) in_info.kbps = (int)(mf.header.bitrate / 1000);
		used = 0; have = sy.pcm.length;
		return 1;
	}
}

static short clip16(mad_fixed_t s)
{
	s = (s + (1L << (MAD_F_FRACBITS - 16))) >> (MAD_F_FRACBITS - 15);
	return (short)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

#endif

static int wav_read(short *pcm, int frames)
{
	static unsigned char b[4096];
	int fb = L.ch * L.bits / 8, n, i, o = 0;
	while (o < frames && wleft >= fb) {
		n = (frames - o) * fb;
		if (n > (int)sizeof b) n = sizeof b - sizeof b % fb;
		if (n > wleft) n = (int)(wleft - wleft % fb);
		n = (int)fread(b, 1, n, in);
		if (n < fb) { wleft = 0; break; }
		wleft -= n; n /= fb;
		for (i = 0; i < n; i++, o++) {
			if (L.bits == 16) {
				pcm[2 * o] = (short)le16(b + i * fb);
				pcm[2 * o + 1] = L.ch == 2 ? (short)le16(b + i * fb + 2) : pcm[2 * o];
			} else {
				pcm[2 * o] = (short)((b[i * fb] - 128) << 8);
				pcm[2 * o + 1] = L.ch == 2 ? (short)((b[i * fb + 1] - 128) << 8) : pcm[2 * o];
			}
		}
	}
	return o;
}

int in_read(short *pcm, int frames)
{
	int o = 0, n;
	if (!in) return 0;
	if (L.wav) return wav_read(pcm, frames);
#ifndef WAV_ONLY
	while (o < frames) {
		const mad_fixed_t *l, *r;
		if (used >= have && !next_frame()) break;
		n = have - used;
		if (n > frames - o) n = frames - o;
		l = sy.pcm.samples[0] + used; r = sy.pcm.channels == 2 ? sy.pcm.samples[1] + used : l;
		used += n;
		while (n--) { pcm[2 * o] = clip16(*l++); pcm[2 * o + 1] = clip16(*r++); o++; }
	}
#endif
	return o;
}
