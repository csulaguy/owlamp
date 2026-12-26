/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* ui.c - see ui.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "ui.h"

struct win win[W_COUNT];
struct settings set;
struct track *pl;
int pl_n, pl_cur = -1;
struct font uifont;

static int stopafter;		/* Ctrl+V */
static unsigned long fadet;	/* Shift+V: when the fade began, 0 = none */
static int plcap, pl_top, pl_anchor;	/* first row shown; where a shift-click range starts */
static int press_ = 0, press_w, inside;	/* the button held down, and whether the pointer is still on it */
static int dragoff, seeking = -1;	/* seeking: posbar thumb while dragged */
static int popup = -1, popsel = -1;	/* open playlist menu (0..4) */
static int wmx, wmy, dockmask, gx[W_COUNT], gy[W_COUNT], rw, rh;
static char msg[200];
static unsigned long msgt, titlet;
static int scrollx, scrolldrag;
static unsigned char bars[19], peaks[19];
static int peakv[19];

/* what can be pressed */
enum { P_NONE, P_PREV, P_PLAY, P_PAUSE, P_STOP, P_NEXT, P_EJECT, P_SHUF, P_REP, P_EQ, P_PLB, P_OPT, P_MIN, P_SHADE, P_CLOSE,
       P_POS, P_VOL, P_BAL, P_CLUT, P_TITLE, P_TIME, P_VIS, P_MOVE,
       P_EQON, P_EQAUTO, P_EQPRE, P_EQBAND, /* +0..10 */ P_EQEND = P_EQBAND + 10,
       P_PLSB, P_PLSIZE, P_PLROW, P_PLMENU, /* +0..4 */ P_PLEND = P_PLMENU + 4 };

#define SK(i) (&skin.s[i])

static void dirty(int w, int x, int y, int cx, int cy)
{
	struct win *v = &win[w];
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x + cx > v->w) cx = v->w - x;
	if (y + cy > v->h) cy = v->h - y;
	if (cx <= 0 || cy <= 0) return;
	if (v->dx1 <= v->dx0) { v->dx0 = x; v->dy0 = y; v->dx1 = x + cx; v->dy1 = y + cy; return; }
	if (x < v->dx0) v->dx0 = x;
	if (y < v->dy0) v->dy0 = y;
	if (x + cx > v->dx1) v->dx1 = x + cx;
	if (y + cy > v->dy1) v->dy1 = y + cy;
}
static void flush(void)
{
	int i;
	for (i = 0; i < W_COUNT; i++) {
		if (win[i].open && win[i].dx1 > win[i].dx0) plat_paint(i);
		win[i].dx0 = win[i].dx1 = 0;
	}
}
static void B(int w, int x, int y, int sheet, int sx, int sy, int cx, int cy)
{
	img_blit(&win[w].im, x, y, SK(sheet), sx, sy, cx, cy);
	dirty(w, x, y, cx, cy);
}
static int down(int p) { return press_ == p && inside; }

/* ------------------------------------------------------------------ text */
static void small_char(int w, int x, int y, int c, int x0, int x1)	/* text.bmp, clipped to x0..x1 */
{
	static const char *row[3] = { "ABCDEFGHIJKLMNOPQRSTUVWXYZ\"@", "0123456789\1.:()-'!_+\\/[]^&%,=$#", "\x8f\x99\x8e?*" };
	const char *p;
	int r, sx = 30 * 5, sy = 0, l = 0, n = 5;
	c = toupper(c & 255);
	if (c == '{') c = '('; if (c == '}') c = ')'; if (c == ';') c = ':'; if (c == '|') c = '!'; if (c == '`') c = '\'';
	if (c && c != ' ') for (r = 0; r < 3; r++) if ((p = strchr(row[r], c)) != 0) { sx = (int)(p - row[r]) * 5; sy = r * 6; break; }
	if (x < x0) l = x0 - x;
	if (x + n > x1) n = x1 - x;
	if (l < n) B(w, x + l, y, S_TEXT, sx + l, sy, n - l, 6);
}
static void small_text(int w, int x, int y, const char *s, int n)	/* exactly n cells */
{
	for (; n > 0; n--, x += 5) small_char(w, x, y, *s ? *s++ : ' ', x, x + 5);
}

static int text_w(const char *s) { int n = 0; for (; *s; s++) n += uifont.w[(unsigned char)*s]; return n; }
static void text(int w, int x, int y, int x1, const char *s, Rgb c)
{
	Img *im = &win[w].im;
	int r, b;
	for (; *s && x < x1; s++) {
		const unsigned short *g = uifont.rows[(unsigned char)*s];
		int cw = uifont.w[(unsigned char)*s];
		for (r = 0; r < uifont.h; r++) {
			unsigned v = g[r];
			if (!v || y + r < 0 || y + r >= im->h) continue;
			for (b = 0; b < cw && x + b < x1; b++) if (v << b & 0x8000) {
				unsigned char *p = PIX(im, x + b, y + r);
				p[0] = (unsigned char)c; p[1] = (unsigned char)(c >> 8); p[2] = (unsigned char)(c >> 16);
			}
		}
		x += cw;
	}
}

static void mmss(char *b, long ms)
{
	long s = ms / 1000;
	if (ms < 0) b[0] = 0;
	else if (s >= 3600) sprintf(b, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	else sprintf(b, "%ld:%02ld", s / 60, s % 60);
}

static const char *track_name(int i)
{
	const char *p = pl[i].path, *b = p;
	static char t[260];
	char *d;
	if (pl[i].title && pl[i].title[0]) return pl[i].title;
	for (; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
	strncpy(t, b, 259); t[259] = 0;
	if ((d = strrchr(t, '.')) != 0) *d = 0;
	return t;
}

/* ------------------------------------------------------------------ main window */
static const struct { short id, x, y, w, h, sheet, sx, sy, px, py; } mbtn[] = {
	{ P_PREV, 16, 88, 23, 18, S_CBUTTONS, 0, 0, 0, 18 }, { P_PLAY, 39, 88, 23, 18, S_CBUTTONS, 23, 0, 23, 18 },
	{ P_PAUSE, 62, 88, 23, 18, S_CBUTTONS, 46, 0, 46, 18 }, { P_STOP, 85, 88, 23, 18, S_CBUTTONS, 69, 0, 69, 18 },
	{ P_NEXT, 108, 88, 22, 18, S_CBUTTONS, 92, 0, 92, 18 }, { P_EJECT, 136, 89, 22, 16, S_CBUTTONS, 114, 0, 114, 16 },
	{ P_OPT, 6, 3, 9, 9, S_TITLEBAR, 0, 0, 0, 9 }, { P_MIN, 244, 3, 9, 9, S_TITLEBAR, 9, 0, 9, 9 },
	{ P_SHADE, 254, 3, 9, 9, S_TITLEBAR, 0, 18, 9, 18 }, { P_CLOSE, 264, 3, 9, 9, S_TITLEBAR, 18, 0, 18, 9 } };
#define NMBTN ((int)(sizeof mbtn / sizeof mbtn[0]))
static const struct { short id, x, w; } sbtn[6] = {	/* window-shade transport, y 2..11 */
	{ P_PREV, 168, 9 }, { P_PLAY, 177, 10 }, { P_PAUSE, 187, 10 }, { P_STOP, 197, 9 }, { P_NEXT, 206, 9 }, { P_EJECT, 215, 10 } };

static void draw_title(void)
{
	struct win *m = &win[W_MAIN];
	int i;
	B(W_MAIN, 0, 0, S_TITLEBAR, 27, m->shade ? (m->active ? 29 : 42) : m->active ? 0 : 15, 275, 14);
	for (i = 6; i < NMBTN; i++) {
		int d = down(mbtn[i].id);
		if (mbtn[i].id == P_SHADE && m->shade) B(W_MAIN, 254, 3, S_TITLEBAR, d ? 9 : 0, 27, 9, 9);
		else if (d || m->active) B(W_MAIN, mbtn[i].x, mbtn[i].y, S_TITLEBAR, d ? mbtn[i].px : mbtn[i].sx, d ? mbtn[i].py : mbtn[i].sy, 9, 9);
	}
}

static void draw_buttons(void)
{
	int i, d;
	if (win[W_MAIN].shade) return;
	for (i = 0; i < 6; i++) {
		d = down(mbtn[i].id);
		B(W_MAIN, mbtn[i].x, mbtn[i].y, S_CBUTTONS, d ? mbtn[i].px : mbtn[i].sx, d ? mbtn[i].py : mbtn[i].sy, mbtn[i].w, mbtn[i].h);
	}
	B(W_MAIN, 164, 89, S_SHUFREP, 28, 30 * set.shuffle + 15 * down(P_SHUF), 47, 15);
	B(W_MAIN, 210, 89, S_SHUFREP, 0, 30 * set.repeat + 15 * down(P_REP), 28, 15);
	B(W_MAIN, 219, 58, S_SHUFREP, 46 * down(P_EQ), 61 + 12 * win[W_EQ].open, 23, 12);
	B(W_MAIN, 242, 58, S_SHUFREP, 23 + 46 * down(P_PLB), 61 + 12 * win[W_PL].open, 23, 12);
	B(W_MAIN, 10, 22, S_TITLEBAR, 304, 0, 8, 43);
	if (press_ == P_CLUT && inside) B(W_MAIN, 10, 22, S_TITLEBAR, 304 + 8 * dragoff, 44, 8, 43);
}

static void draw_sliders(void)
{
	int f, d;
	if (win[W_MAIN].shade) return;
	f = (set.vol * 27 + 50) / 100; d = press_ == P_VOL;
	B(W_MAIN, 107, 57, S_VOLUME, 0, 15 * f, 68, 13);
	if (SK(S_VOLUME)->h > 422) B(W_MAIN, 107 + set.vol * 51 / 100, 58, S_VOLUME, d ? 0 : 15, 422, 14, 11);
	f = (abs(set.bal) * 27 + 50) / 100; d = press_ == P_BAL;
	B(W_MAIN, 177, 57, S_BALANCE, 9, 15 * f, 38, 13);
	if (SK(S_BALANCE)->h > 422) B(W_MAIN, 177 + (set.bal + 100) * 24 / 200, 58, S_BALANCE, d ? 0 : 15, 422, 14, 11);
}

static int lastthumb;
static void draw_pos(void)
{
	long len = play_len(), pos = play_pos();
	int x, on = play_state() != ST_STOP && len > 0;
	if (win[W_MAIN].shade) {
		B(W_MAIN, 226, 4, S_TITLEBAR, 0, 36, 17, 7);
		x = seeking >= 0 ? seeking * 13 / 219 : on ? (int)((double)pos * 13 / len) : 0;
		if (on) B(W_MAIN, 227 + (x > 12 ? 12 : x), 4, S_TITLEBAR, x < 4 ? 17 : x < 9 ? 20 : 23, 36, 3, 7);
		lastthumb = x;
		return;
	}
	x = seeking >= 0 ? seeking : on ? (int)((double)pos * 219 / len) : 0;
	if (x > 219) x = 219;
	B(W_MAIN, 16, 72, S_POSBAR, 0, 0, 248, 10);
	if (on) B(W_MAIN, 16 + x, 72, S_POSBAR, press_ == P_POS ? 278 : 248, 0, 29, 10);
	lastthumb = x;
}

static char lastdigits[8];
static void draw_time(int force)
{
	long len = play_len(), t = play_pos();
	int st = play_state(), neg = 0, i;
	char d[8];
	if (seeking >= 0 && len > 0) t = (long)((double)seeking * len / 219);
	if (set.remain && len > 0) { t = len - t; if (t < 0) t = 0; neg = 1; }
	t /= 1000;
	if (t > 5999) t /= 60;		/* hours:minutes */
	if (st == ST_STOP || (st == ST_PAUSE && plat_ms() / 500 & 1)) strcpy(d, " ::::");
	else sprintf(d, "%c%02ld%02ld", neg ? '-' : ' ', t / 60, t % 60);
	if (!force && !strcmp(d, lastdigits)) return;
	strcpy(lastdigits, d);
	if (win[W_MAIN].shade) {
		static const short x[5] = { 127, 133, 138, 147, 152 };
		for (i = 0; i < 5; i++) small_char(W_MAIN, x[i], 4, d[i] == ':' ? ' ' : d[i], 0, 275);
		return;
	}
	{	static const short x[5] = { 36, 48, 60, 78, 90 };
		int ex = SK(S_NUMS_EX)->px != 0, sh = ex ? S_NUMS_EX : S_NUMBERS;
		if (ex) B(W_MAIN, x[0], 26, sh, neg && d[0] == '-' ? 99 : 90, 0, 9, 13);
		else B(W_MAIN, x[0] + 2, 32, sh, neg && d[0] == '-' ? 20 : 9, 6, 5, 1);
		for (i = 1; i < 5; i++) B(W_MAIN, x[i], 26, sh, d[i] == ':' ? 90 : (d[i] - '0') * 9, 0, 9, 13);
	}
}

static void title_string(char *b)
{
	char t[16];
	if (msg[0]) { strcpy(b, msg); return; }
	if (pl_cur < 0 || pl_cur >= pl_n) { strcpy(b, "OwlAmp " VERSION); return; }
	mmss(t, pl[pl_cur].ms);
	sprintf(b, "%d. %.220s%s%s%s", pl_cur + 1, track_name(pl_cur), t[0] ? " (" : "", t, t[0] ? ")" : "");
}

static char lasttitle[300];
static int lastscroll;
static void draw_songtitle(int force)
{
	char b[300], c[320];
	int n, i, x;
	if (win[W_MAIN].shade) return;
	title_string(b);
	if (strcmp(b, lasttitle)) { strcpy(lasttitle, b); scrollx = 0; titlet = plat_ms(); force = 1; }
	n = (int)strlen(b);
	if (n * 5 <= 154) { if (force) small_text(W_MAIN, 111, 27, b, 31); return; }
	if (!force && scrollx == lastscroll) return;
	lastscroll = scrollx;
	sprintf(c, "%s  ***  ", b);
	n = (int)strlen(c);
	for (x = 111 - scrollx % 5, i = scrollx / 5; x < 265; x += 5, i++) small_char(W_MAIN, x, 27, c[i % n], 111, 265);
}

static int lkb = -1, lkh, lch, lst;
static void draw_status(int force)
{
	int kb, kh, ch, st = play_state();
	char b[12];
	play_format(&kb, &kh, &ch);
	if (st == ST_STOP) kb = kh = ch = 0;
	if (!force && kb == lkb && kh == lkh && ch == lch && st == lst) return;
	lkb = kb; lkh = kh; lch = ch; lst = st;
	if (win[W_MAIN].shade) return;
	if (kb) sprintf(b, kb > 999 ? "%2dH" : "%3d", kb > 999 ? kb / 100 : kb); else b[0] = 0;
	small_text(W_MAIN, 111, 43, b, 3);
	if (kh) sprintf(b, "%2d", kh); else b[0] = 0;
	small_text(W_MAIN, 156, 43, b, 2);
	B(W_MAIN, 212, 41, S_MONOSTER, 29, ch == 1 ? 0 : 12, 27, 12);
	B(W_MAIN, 239, 41, S_MONOSTER, 0, ch == 2 ? 0 : 12, 29, 12);
	B(W_MAIN, 26, 28, S_PLAYPAUS, st == ST_PLAY ? 0 : st == ST_PAUSE ? 9 : 18, 0, 9, 9);
	if (st == ST_PLAY) B(W_MAIN, 24, 28, S_PLAYPAUS, 36, 0, 3, 9);
}

/* ------------------------------------------------------------------ analyser */
#define FFTN 512
static void fft(float *re, float *im)
{
	static float c[FFTN / 2], s[FFTN / 2];
	static int up;
	int i, j, k, m, step;
	if (!up) { for (i = 0; i < FFTN / 2; i++) { c[i] = (float)cos(2 * 3.14159265 * i / FFTN); s[i] = (float)sin(2 * 3.14159265 * i / FFTN); } up = 1; }
	for (i = 1, j = 0; i < FFTN; i++) {
		for (k = FFTN >> 1; j & k; k >>= 1) j ^= k;
		j |= k;
		if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; }
	}
	for (m = 1; m < FFTN; m <<= 1) {
		step = FFTN / (2 * m);
		for (k = 0; k < m; k++) {
			float wr = c[k * step], wi = -s[k * step];
			for (i = k; i < FFTN; i += 2 * m) {
				float tr = re[i + m] * wr - im[i + m] * wi, ti = re[i + m] * wi + im[i + m] * wr;
				re[i + m] = re[i] - tr; im[i + m] = im[i] - ti; re[i] += tr; im[i] += ti;
			}
		}
	}
}

static void vis_bg(Img *im, int x, int y, int w, int h)
{
	int i, j;
	img_fill(im, x, y, w, h, skin.vis[0]);
	for (j = 1; j < h; j += 2) for (i = 0; i < w; i += 2) img_fill(im, x + i, y + j, 1, 1, skin.vis[1]);
}

static int visblank;
static void draw_vis(void)
{
	static short pcm[FFTN];
	static float re[FFTN], im[FFTN];
	int x = 24, y = 43, i, j, got, small = win[W_MAIN].shade;
	Img *d = &win[W_MAIN].im;
	got = set.vismode < 2 && play_state() == ST_PLAY && play_wave(pcm, FFTN);
	if (!got && play_state() == ST_PAUSE) return;
	if (!got) {
		int any = 0;
		for (i = 0; i < 19; i++) { any |= bars[i] | peaks[i]; bars[i] = peaks[i] = 0; }
		if (!any && visblank) return;
	}
	visblank = !got;
	if (small) { x = 79; y = 5; img_fill(d, x, y, 38, 5, skin.vis[0]); dirty(W_MAIN, x, y, 38, 5); }
	else { vis_bg(d, x, y, 76, 16); dirty(W_MAIN, x, y, 76, 16); }
	if (!got) return;
	if (set.vismode == 1) {		/* oscilloscope */
		int n = small ? 38 : 76, h = small ? 5 : 16, last = -1;
		for (i = 0; i < n; i++) {
			int v = h / 2 - (int)((long)pcm[i * FFTN / n] * h / 40000), a, b;
			if (v < 0) v = 0;
			if (v >= h) v = h - 1;
			a = last < 0 ? v : last < v ? last + 1 : v; b = last < 0 || last <= v ? v : last - 1;
			if (b < a) b = a;
			j = abs(v - h / 2) * 5 / (h / 2 + 1);
			img_fill(d, x + i, y + a, 1, b - a + 1, skin.vis[18 + (j > 4 ? 4 : j)]);
			last = v;
		}
		return;
	}
	for (i = 0; i < FFTN; i++) { re[i] = pcm[i] * (float)(1.0 / 32768) * (i < FFTN / 2 ? i : FFTN - i) * (2.0f / FFTN); im[i] = 0; }
	fft(re, im);
	for (i = 0; i < 19; i++) {	/* 19 bars, about evenly spaced to the ear, up to 16 kHz */
		static const short edge[20] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 19, 24, 30, 38, 48, 60, 76, 96, 126, 186 };
		float m = 0;
		int v;
		for (j = edge[i]; j < edge[i + 1]; j++) { float p = re[j] * re[j] + im[j] * im[j]; if (p > m) m = p; }
		v = m > 1e-9f ? (int)((10 * log10(m) + 16 + i * 0.7) * 16 / 48 + 0.5) : 0;
		if (v < 0) v = 0;
		if (v > 15) v = 15;
		if (v >= bars[i]) bars[i] = (unsigned char)v; else bars[i] = (unsigned char)(bars[i] > 2 ? (bars[i] - 2 > v ? bars[i] - 2 : v) : v);
		if (bars[i] >= peaks[i]) { peaks[i] = bars[i]; peakv[i] = 0; }
		else if (++peakv[i] > 8 && peaks[i]) { peaks[i]--; peakv[i] = 6; }
		if (small) { for (j = 0; j < bars[i] / 3; j++) img_fill(d, x + 2 * i, y + 4 - j, 1, 1, skin.vis[2 + 15 - 3 * j]); continue; }
		for (j = 0; j < bars[i]; j++) img_fill(d, x + 4 * i, y + 15 - j, 3, 1, skin.vis[2 + 15 - j]);
		if (peaks[i]) img_fill(d, x + 4 * i, y + 15 - peaks[i], 3, 1, skin.vis[23]);
	}
}

static void draw_main(void)
{
	if (!win[W_MAIN].shade) B(W_MAIN, 0, 0, S_MAIN, 0, 0, 275, 116);
	draw_title(); draw_buttons(); draw_sliders(); draw_status(1); draw_time(1); draw_songtitle(1); draw_pos();
	visblank = 0; draw_vis();
}

/* ------------------------------------------------------------------ equalizer */
#define EQY(v) ((120 - (v)) * 52 / 240)		/* thumb travel 0..52 */
static void draw_eq(void)
{
	int i, x, y, last = 0;
	Img *d = &win[W_EQ].im;
	double p[14];
	B(W_EQ, 0, 0, S_EQMAIN, 0, 0, 275, 116);
	B(W_EQ, 0, 0, S_EQMAIN, 0, win[W_EQ].active ? 134 : 149, 275, 14);
	if (down(P_CLOSE) && press_w == W_EQ) B(W_EQ, 264, 3, S_EQMAIN, 0, 125, 9, 9);
	B(W_EQ, 14, 18, S_EQMAIN, 10 + 59 * set.eq_on + 118 * down(P_EQON), 119, 26, 12);
	B(W_EQ, 40, 18, S_EQMAIN, 36 + 59 * set.eq_auto + 118 * down(P_EQAUTO), 119, 32, 12);
	B(W_EQ, 217, 18, S_EQMAIN, 224, 164 + 12 * down(P_EQPRE), 44, 12);
	for (i = 0; i < 11; i++) {
		int f = (set.eq[i] + 120) * 27 / 240;
		x = i ? 60 + 18 * i : 21;
		B(W_EQ, x, 38, S_EQMAIN, 13 + 15 * (f % 14), 164 + 65 * (f / 14), 14, 63);
		B(W_EQ, x + 1, 38 + EQY(set.eq[i]), S_EQMAIN, 0, press_ == P_EQBAND + i ? 176 : 164, 11, 11);
	}
	B(W_EQ, 86, 17, S_EQMAIN, 0, 294, 113, 19);
	B(W_EQ, 86, 17 + (120 - set.eq[0]) * 18 / 240, S_EQMAIN, 0, 314, 113, 1);
	for (i = 0; i < 10; i++) p[i + 1] = (120 - set.eq[i + 1]) * 18.0 / 240;
	p[0] = p[1]; p[11] = p[12] = p[10];
	for (x = 0; x < 109; x++) {	/* a smooth curve through the ten bands */
		double u = x / 12.0, t, a, b, c, e, v;
		int k = (int)u + 1, from, to;
		if (k > 9) { k = 9; }
		t = u - (k - 1);
		a = p[k - 1]; b = p[k]; c = p[k + 1]; e = p[k + 2];
		v = b + t * (c - a) / 2 + t * t * (a - 2.5 * b + 2 * c - e / 2) + t * t * t * ((e - a) / 2 + 1.5 * (b - c));
		y = (int)(v + 0.5);
		if (y < 0) y = 0;
		if (y > 18) y = 18;
		if (!x) last = y;
		from = last < y ? last : y; to = last < y ? y : last;
		for (; from <= to; from++) img_blit(d, 88 + x, 17 + from, SK(S_EQMAIN), 115, 294 + from, 1, 1);
		last = y;
	}
}

/* ------------------------------------------------------------------ playlist */
static int pl_rowh(void) { return uifont.h > 0 ? uifont.h : 10; }
static int pl_rows(void) { return (win[W_PL].h - 58) / pl_rowh(); }
static int pl_maxtop(void) { int m = pl_n - pl_rows(); return m > 0 ? m : 0; }

static const struct { short n, sx; short act[4]; } pops[5] = {	/* sprite column; buttons from the top row down */
	{ 3, 0, { ASK_URL, ASK_DIR, ASK_FILES, 0 } }, { 4, 54, { 100, 101, 102, 103 } }, { 3, 104, { 110, 111, 112, 0 } },
	{ 3, 154, { 120, ASK_INFO, ASK_MENU, 0 } }, { 3, 204, { 130, ASK_SAVELIST, ASK_LOADLIST, 0 } } };
static int pop_x(int i) { return i < 4 ? 14 + 29 * i : win[W_PL].w - 44; }

static void draw_plstatus(void)
{
	int i, W = win[W_PL].w, H = win[W_PL].h, any = 0, unk = 0, unks = 0;
	long tot = 0, sel = 0;
	char a[16], b[16], c[64];
	if (win[W_PL].shade) return;
	for (i = 0; i < pl_n; i++) {
		if (pl[i].ms < 0) unk = 1; else tot += pl[i].ms / 1000;
		if (pl[i].sel) { any = 1; if (pl[i].ms < 0) unks = 1; else sel += pl[i].ms / 1000; }
	}
	mmss(a, any ? sel * 1000 : 0); mmss(b, tot * 1000);
	sprintf(c, "%s%s/%s%s", a, unks ? "+" : "", b, unk ? "+" : "");
	small_text(W_PL, W - 143, H - 28, c, 18);
	{	long len = play_len(), t = play_pos();
		if (play_state() == ST_STOP) strcpy(c, "");
		else { if (set.remain && len > 0) t = len - t; mmss(a, t); sprintf(c, "%*s", 6, a); if (set.remain) c[0] = '-'; }
		small_text(W_PL, W - 87, H - 15, c + (strlen(c) > 6 ? strlen(c) - 6 : 0), 6); }
}

static void draw_pl(void)
{
	struct win *v = &win[W_PL];
	int W = v->w, H = v->h, x, y, i, a = v->active ? 0 : 21, mid, rh_ = pl_rowh(), rows;
	char b[300], t[16];
	if (v->shade) {
		B(W_PL, 0, 0, S_PLEDIT, 72, 42, 25, 14);
		for (x = 25; x < W - 50; x += 25) B(W_PL, x, 0, S_PLEDIT, 72, 57, 25, 14);
		B(W_PL, W - 50, 0, S_PLEDIT, 99, v->active ? 42 : 57, 50, 14);
		if (pl_cur >= 0 && pl_cur < pl_n) {
			sprintf(b, "%d. %.200s", pl_cur + 1, track_name(pl_cur)); mmss(t, pl[pl_cur].ms);
			for (i = 0, x = 5; b[i] && x + 5 < W - 60; i++, x += 5) small_char(W_PL, x, 4, b[i], 0, W);
			for (i = (int)strlen(t) - 1, x = W - 35; i >= 0; i--, x -= 5) small_char(W_PL, x, 4, t[i], 0, W);
		}
		if (down(P_SHADE)) B(W_PL, W - 21, 3, S_PLEDIT, 150, 42, 9, 9);
		if (down(P_CLOSE)) B(W_PL, W - 11, 3, S_PLEDIT, 52, 42, 9, 9);
		return;
	}
	for (x = 25; x < W - 25; x += 25) B(W_PL, x, 0, S_PLEDIT, 127, a, 25, 20);
	mid = (W - 100) / 2;
	B(W_PL, 0, 0, S_PLEDIT, 0, a, 25, 20); B(W_PL, mid, 0, S_PLEDIT, 26, a, 100, 20); B(W_PL, W - 25, 0, S_PLEDIT, 153, a, 25, 20);
	if (press_w == W_PL && down(P_CLOSE)) B(W_PL, W - 11, 3, S_PLEDIT, 52, 42, 9, 9);
	if (press_w == W_PL && down(P_SHADE)) B(W_PL, W - 21, 3, S_PLEDIT, 62, 42, 9, 9);
	for (y = 20; y < H - 38; y += 29) { B(W_PL, 0, y, S_PLEDIT, 0, 42, 12, 29); B(W_PL, W - 20, y, S_PLEDIT, 31, 42, 20, 29); }
	for (x = 125; x < W - 150; x += 25) B(W_PL, x, H - 38, S_PLEDIT, 179, 0, 25, 38);
	if (W >= 350) B(W_PL, W - 225, H - 38, S_PLEDIT, 205, 0, 75, 38);
	B(W_PL, 0, H - 38, S_PLEDIT, 0, 72, 125, 38); B(W_PL, W - 150, H - 38, S_PLEDIT, 126, 72, 150, 38);
	img_fill(&v->im, 12, 20, W - 32, H - 58, skin.pl_bg);
	rows = pl_rows();
	if (pl_top > pl_maxtop()) pl_top = pl_maxtop();
	for (i = 0; i < rows && pl_top + i < pl_n; i++) {
		int k = pl_top + i, tw;
		Rgb c = k == pl_cur ? skin.pl_current : skin.pl_normal;
		y = 20 + 1 + i * rh_;
		if (pl[k].sel) img_fill(&v->im, 12, y, W - 32, rh_, skin.pl_selbg);
		mmss(t, pl[k].ms); tw = text_w(t);
		sprintf(b, "%d. %.260s", k + 1, track_name(k));
		text(W_PL, 15, y, W - 26 - tw, b, c);
		text(W_PL, W - 22 - tw, y, W - 20, t, c);
	}
	y = 20 + (pl_maxtop() ? (int)((long)pl_top * (H - 58 - 18) / pl_maxtop()) : 0);
	B(W_PL, W - 15, y, S_PLEDIT, press_ == P_PLSB ? 61 : 52, 53, 8, 18);
	draw_plstatus();
	if (popup >= 0) for (i = 0; i < pops[popup].n; i++) {
		y = H - 30 - 18 * (pops[popup].n - 1 - i);
		B(W_PL, pop_x(popup), y, S_PLEDIT, pops[popup].sx + (i == popsel ? 23 : 0), 111 + 19 * i, 22, 18);
	}
	dirty(W_PL, 0, 0, W, H);
}

static void draw(int w)
{
	if (!win[w].open || !win[w].im.px) return;
	if (w == W_MAIN) draw_main(); else if (w == W_EQ) draw_eq(); else draw_pl();
	dirty(w, 0, 0, win[w].w, win[w].h);
}
void ui_redraw(void) { int i; for (i = 0; i < W_COUNT; i++) draw(i); flush(); }

/* a window's size as it should be now, and an image of that size */
static void resize(int w, int cx, int cy)
{
	struct win *v = &win[w];
	if (v->shade) cy = 14;
	if (!v->im.px || v->im.w != cx || v->im.h != cy) { img_free(&v->im); img_new(&v->im, cx, cy); }
	v->w = cx; v->h = cy;
	v->dx0 = v->dx1 = 0;
	plat_layout(w);
	draw(w);
}

static int plw = 275, plh = 232;	/* the playlist's size when not rolled up */
void ui_open(int w, int open)
{
	win[w].open = open;
	if (w == W_PL) resize(w, plw, plh); else resize(w, 275, 116);
	draw_buttons();
	flush();
}
static void shade(int w)
{
	win[w].shade = !win[w].shade;
	if (w == W_PL) resize(w, plw, plh); else resize(w, 275, 116);
}

void ui_message(const char *s) { strncpy(msg, s, sizeof msg - 1); msgt = plat_ms(); draw_songtitle(0); }

void ui_init(void)
{
	win[W_MAIN].open = 1; win[W_MAIN].active = 1;
	resize(W_MAIN, 275, 116); resize(W_EQ, 275, 116); resize(W_PL, plw, plh);
	play_volume(set.vol, set.bal); play_eq(set.eq_on, set.eq);
}

void ui_skin(const char *path)
{
	if (skin_load(path)) { ui_message("Can't load that skin"); flush(); return; }
	if (path != set.skin) { strncpy(set.skin, path, sizeof set.skin - 1); set.skin[sizeof set.skin - 1] = 0; }
	ui_redraw();
}

void ui_active(int w, int on)
{
	if (win[w].active == on) return;
	win[w].active = on;
	if (w == W_MAIN) draw_title(), draw_time(1), draw_pos(), visblank = 0, draw_vis(); else draw(w);
	flush();
}

/* ------------------------------------------------------------------ the list */
static char *dup(const char *s) { char *p = malloc(strlen(s) + 1); if (p) strcpy(p, s); return p; }

static void add_one(const char *path, const char *title, long ms)
{
	if (pl_n == plcap) {
		struct track *n = realloc(pl, (plcap + 64) * sizeof *pl);
		if (!n) return;
		pl = n; plcap += 64;
	}
	memset(&pl[pl_n], 0, sizeof *pl);
	if (!(pl[pl_n].path = dup(path))) return;
	if (title && title[0]) pl[pl_n].title = dup(title);
	pl[pl_n].ms = ms;
	pl_n++;
}

static int has_ext(const char *p, const char *e)
{
	int n = (int)strlen(p), m = (int)strlen(e), i;
	if (n < m) return 0;
	for (i = 0; i < m; i++) if (tolower((unsigned char)p[n - m + i]) != e[i]) return 0;
	return 1;
}

void pl_add(const char *path)
{
	FILE *f;
	char l[600], full[1200], title[260];
	long ms = -1;
	int pls = has_ext(path, ".pls"), dl;
	const char *q, *b = path;
	if (!pls && !has_ext(path, ".m3u")) { add_one(path, 0, -1); return; }
	if (!(f = fopen(path, "r"))) return;
	for (q = path; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
	dl = (int)(b - path); if (dl > 500) dl = 500;
	title[0] = 0;
	while (fgets(l, sizeof l, f)) {
		char *p = l;
		l[strcspn(l, "\r\n")] = 0;
		if (pls) { if (strncmp(l, "File", 4) || !(p = strchr(l, '='))) continue; p++; }
		else if (*p == '#') {
			if (!strncmp(p, "#EXTINF:", 8)) {
				long s = strtol(p + 8, &p, 10);
				ms = s > 0 ? s * 1000 : -1;
				if (*p == ',') { strncpy(title, p + 1, 259); title[259] = 0; }
			}
			continue;
		}
		if (!*p) continue;
		if (p[0] == '\\' && p[1] != '\\' && dl > 1 && path[1] == ':') sprintf(full, "%.2s%s", path, p);
		else if (p[0] == '\\' || p[0] == '/' || p[1] == ':' || strstr(p, "://")) strcpy(full, p);
		else sprintf(full, "%.*s%s", dl, path, p);
		add_one(full, title, ms);
		title[0] = 0; ms = -1;
	}
	fclose(f);
}

int pl_save(const char *path)
{
	FILE *f = fopen(path, "w");
	int i;
	if (!f) return -1;
	fprintf(f, "#EXTM3U\n");
	for (i = 0; i < pl_n; i++) fprintf(f, "#EXTINF:%ld,%s\n%s\n", pl[i].ms < 0 ? -1 : pl[i].ms / 1000, track_name(i), pl[i].path);
	i = ferror(f);
	return fclose(f) || i ? -1 : 0;
}

static void pl_remove(int which)	/* 0 all, 1 all but the selected, 2 the selected, 3 files that are gone */
{
	int i, o = 0, cur = -1;
	for (i = 0; i < pl_n; i++) {
		int gone = which == 0 || (which == 1 && !pl[i].sel) || (which == 2 && pl[i].sel);
		if (which == 3) { FILE *f = fopen(pl[i].path, "rb"); gone = !f; if (f) fclose(f); }
		if (gone) { free(pl[i].path); free(pl[i].title); continue; }
		if (i == pl_cur) cur = o;
		pl[o++] = pl[i];
	}
	pl_n = o; pl_cur = cur; pl_anchor = 0;
}
void pl_clear(void) { pl_remove(0); }

static int by_name(const void *a, const void *b)
{
	const char *x = ((const struct track *)a)->path, *y = ((const struct track *)b)->path;
	while (*x && tolower((unsigned char)*x) == tolower((unsigned char)*y)) x++, y++;
	return tolower((unsigned char)*x) - tolower((unsigned char)*y);
}

static void probe(int i)
{
	char t[256];
	long ms;
	pl[i].probed = 1;
	if (plat_probe(pl[i].path, &ms, t, sizeof t)) return;
	pl[i].ms = ms;
	if (t[0]) { free(pl[i].title); pl[i].title = dup(t); }
}

static void pl_show(int i)
{
	if (i < pl_top) pl_top = i;
	if (i >= pl_top + pl_rows()) pl_top = i - pl_rows() + 1;
	if (pl_top < 0) pl_top = 0;
}

static void fade_end(void) { if (fadet) { fadet = 0; play_volume(set.vol, set.bal); } }

void pl_play(int i)
{
	if (i < 0 || i >= pl_n) return;
	pl_cur = i;
	stopafter = 0; fade_end();
	if (!pl[i].probed) probe(i);
	if (play_open(pl[i].path)) { play_stop(); ui_message("Can't play this file"); }
	pl_show(i);
	draw(W_PL);
	draw_status(0); draw_time(1); draw_pos(); draw_songtitle(0);
	flush();
}

static int step(int dir)	/* the song after (or before) this one; -1 at the end */
{
	int n;
	if (!pl_n) return -1;
	if (set.shuffle && pl_n > 1) { do n = rand() % pl_n; while (n == pl_cur); return n; }
	n = pl_cur + dir;
	if (n >= 0 && n < pl_n) return n;
	return set.repeat ? (n < 0 ? pl_n - 1 : 0) : -1;
}
void ui_track_ended(void)
{
	int n = stopafter ? -1 : step(1);
	stopafter = 0; fade_end();
	if (n >= 0) pl_play(n);
	else { play_stop(); draw_status(0); draw_time(1); draw_pos(); draw_vis(); flush(); }
}

/* ------------------------------------------------------------------ commands */
static void set_vol(int v)
{
	char b[40];
	set.vol = v < 0 ? 0 : v > 100 ? 100 : v;
	play_volume(set.vol, set.bal);
	draw_sliders();
	sprintf(b, "Volume: %d%%", set.vol); ui_message(b);
}
static void set_bal(int v)
{
	char b[40];
	if (v > -12 && v < 12) v = 0;
	set.bal = v < -100 ? -100 : v > 100 ? 100 : v;
	play_volume(set.vol, set.bal);
	draw_sliders();
	if (set.bal) sprintf(b, "Balance: %d%% %s", abs(set.bal), set.bal < 0 ? "left" : "right"); else strcpy(b, "Balance: center");
	ui_message(b);
}
static void set_eq(int i, int v)
{
	static const char *f[11] = { "Preamp", "60 Hz", "170 Hz", "310 Hz", "600 Hz", "1 kHz", "3 kHz", "6 kHz", "12 kHz", "14 kHz", "16 kHz" };
	char b[40];
	if (v > -7 && v < 7) v = 0;
	set.eq[i] = v < -120 ? -120 : v > 120 ? 120 : v;
	play_eq(set.eq_on, set.eq);
	draw(W_EQ);
	sprintf(b, "EQ: %s %+.1f dB", f[i], set.eq[i] / 10.0); ui_message(b);
}

static void ask(int what, int w, int x, int y) { flush(); plat_ask(what, w, x, y); }

static void act(int p, int w)
{
	int n;
	switch (p) {
	case P_PREV: if ((n = step(-1)) >= 0) pl_play(n); else if (pl_cur >= 0) pl_play(pl_cur); break;
	case P_NEXT: if ((n = step(1)) >= 0) pl_play(n); break;
	case P_PLAY:
		if (play_state() == ST_PAUSE) { play_pause(0); break; }
		if (!pl_n) { ask(ASK_FILES, W_MAIN, 136, 89); break; }
		pl_play(pl_cur < 0 ? 0 : pl_cur);
		break;
	case P_PAUSE: if (play_state() != ST_STOP) play_pause(play_state() == ST_PLAY); break;
	case P_STOP: play_stop(); stopafter = 0; fade_end(); break;
	case P_EJECT: ask(ASK_FILES, W_MAIN, 136, 89); break;
	case P_SHUF: set.shuffle = !set.shuffle; break;
	case P_REP: set.repeat = !set.repeat; break;
	case P_EQ: ui_open(W_EQ, !win[W_EQ].open); break;
	case P_PLB: ui_open(W_PL, !win[W_PL].open); break;
	case P_OPT: ask(ASK_MENU, W_MAIN, 6, 12); break;
	case P_MIN: plat_minimize(); break;
	case P_SHADE: shade(w); break;
	case P_CLOSE: if (w == W_MAIN) { plat_quit(); return; } ui_open(w, 0); break;
	case P_EQON: set.eq_on = !set.eq_on; play_eq(set.eq_on, set.eq); draw(W_EQ); break;
	case P_EQAUTO: set.eq_auto = !set.eq_auto; draw(W_EQ); break;
	case P_EQPRE: ask(ASK_PRESETS, W_EQ, 217, 30); break;
	}
	draw_buttons(); draw_status(0); draw_time(1); draw_pos();
}

static void pl_act(int a)
{
	int i;
	switch (a) {
	case 100: pl_remove(0); break;
	case 101: pl_remove(1); break;
	case 102: pl_remove(2); break;
	case 103: pl_remove(3); break;
	case 110: for (i = 0; i < pl_n; i++) pl[i].sel = !pl[i].sel; break;
	case 111: for (i = 0; i < pl_n; i++) pl[i].sel = 0; break;
	case 112: for (i = 0; i < pl_n; i++) pl[i].sel = 1; break;
	case 120: {
		char *cur = pl_cur >= 0 ? pl[pl_cur].path : 0;
		qsort(pl, pl_n, sizeof *pl, by_name);
		for (i = 0; i < pl_n; i++) if (pl[i].path == cur) pl_cur = i;
		break; }
	case 130: pl_clear(); break;
	default: draw(W_PL); ask(a, W_PL, 14, win[W_PL].h - 48); break;
	}
	draw(W_PL);
}

/* ------------------------------------------------------------------ mouse */
static int in(int x, int y, int bx, int by, int w, int h) { return x >= bx && y >= by && x < bx + w && y < by + h; }

static int hit(int w, int x, int y)
{
	int i, W = win[w].w, H = win[w].h;
	if (w == W_MAIN) {
		for (i = win[w].shade ? 6 : 0; i < NMBTN; i++) if (in(x, y, mbtn[i].x, mbtn[i].y, mbtn[i].w, mbtn[i].h)) return mbtn[i].id;
		if (win[w].shade) {
			for (i = 0; i < 6; i++) if (in(x, y, sbtn[i].x, 2, sbtn[i].w, 10)) return sbtn[i].id;
			if (in(x, y, 226, 4, 17, 7)) return P_POS;
			if (in(x, y, 126, 3, 33, 8)) return P_TIME;
			if (in(x, y, 79, 4, 38, 7)) return P_VIS;
			return P_MOVE;
		}
		if (in(x, y, 164, 89, 46, 15)) return P_SHUF;
		if (in(x, y, 210, 89, 28, 15)) return P_REP;
		if (in(x, y, 219, 58, 23, 12)) return P_EQ;
		if (in(x, y, 242, 58, 23, 12)) return P_PLB;
		if (in(x, y, 16, 72, 248, 10)) return P_POS;
		if (in(x, y, 107, 57, 68, 13)) return P_VOL;
		if (in(x, y, 177, 57, 38, 13)) return P_BAL;
		if (in(x, y, 10, 22, 8, 43)) return P_CLUT;
		if (in(x, y, 111, 24, 154, 12)) return P_TITLE;
		if (in(x, y, 36, 26, 63, 13)) return P_TIME;
		if (in(x, y, 24, 43, 76, 16)) return P_VIS;
		return P_MOVE;
	}
	if (w == W_EQ) {
		if (in(x, y, 264, 3, 9, 9)) return P_CLOSE;
		if (in(x, y, 14, 18, 26, 12)) return P_EQON;
		if (in(x, y, 40, 18, 32, 12)) return P_EQAUTO;
		if (in(x, y, 217, 18, 44, 12)) return P_EQPRE;
		for (i = 0; i < 11; i++) if (in(x, y, i ? 60 + 18 * i : 21, 38, 14, 63)) return P_EQBAND + i;
		return P_MOVE;
	}
	if (in(x, y, W - 11, 3, 9, 9)) return P_CLOSE;
	if (in(x, y, W - 21, 3, 9, 9)) return P_SHADE;
	if (win[w].shade) return P_MOVE;
	if (in(x, y, W - 20, H - 20, 20, 20)) return P_PLSIZE;
	if (in(x, y, W - 15, 20, 8, H - 58)) return P_PLSB;
	if (in(x, y, 12, 20, W - 32, H - 58)) return P_PLROW;
	for (i = 0; i < 5; i++) if (in(x, y, pop_x(i), H - 30, 22, 18)) return P_PLMENU + i;
	if (y >= H - 17 && y < H - 7) {
		static const short e[7] = { 4, 13, 22, 31, 40, 49, 59 };
		static const short id[6] = { P_PREV, P_PLAY, P_PAUSE, P_STOP, P_NEXT, P_EJECT };
		for (i = 0; i < 6; i++) if (x >= W - 150 + e[i] && x < W - 150 + e[i + 1]) return id[i];
	}
	return P_MOVE;
}

/* windows stuck to the main one, directly or through each other, move with it */
static int touching(const struct win *a, const struct win *b)
{
	int k = set.dbl ? 2 : 1, aw = a->w * k, ah = a->h * k, bw = b->w * k, bh = b->h * k;
	if ((a->x + aw == b->x || b->x + bw == a->x) && a->y <= b->y + bh && b->y <= a->y + ah) return 1;
	return (a->y + ah == b->y || b->y + bh == a->y) && a->x <= b->x + bw && b->x <= a->x + aw;
}

static void snap(int w, int *px, int *py)
{
	int k = set.dbl ? 2 : 1, W = win[w].w * k, H = win[w].h * k, sw, sh, i, x = *px, y = *py;
	plat_screen(&sw, &sh);
#define NEAR(a, b) (abs((a) - (b)) < 10)
	for (i = 0; i < W_COUNT; i++) {
		struct win *o = &win[i];
		int ow = o->w * k, oh = o->h * k;
		if (!o->open || (dockmask >> i & 1)) continue;
		if (y <= o->y + oh + 9 && y + H >= o->y - 9) { if (NEAR(x, o->x + ow)) x = o->x + ow; else if (NEAR(x + W, o->x)) x = o->x - W; }
		if (x <= o->x + ow + 9 && x + W >= o->x - 9) { if (NEAR(y, o->y + oh)) y = o->y + oh; else if (NEAR(y + H, o->y)) y = o->y - H; }
		if (y == o->y + oh || y + H == o->y) { if (NEAR(x, o->x)) x = o->x; else if (NEAR(x + W, o->x + ow)) x = o->x + ow - W; }
		if (x == o->x + ow || x + W == o->x) { if (NEAR(y, o->y)) y = o->y; else if (NEAR(y + H, o->y + oh)) y = o->y + oh - H; }
	}
	if (NEAR(x, 0)) x = 0; else if (NEAR(x + W, sw)) x = sw - W;
	if (NEAR(y, 0)) y = 0; else if (NEAR(y + H, sh)) y = sh - H;
	*px = x; *py = y;
}

static void begin_move(int w, int sx, int sy)
{
	int i, j, again;
	wmx = sx; wmy = sy; dockmask = 1 << w;
	if (w == W_MAIN) do {
		again = 0;
		for (i = 0; i < W_COUNT; i++) if (win[i].open && !(dockmask >> i & 1))
			for (j = 0; j < W_COUNT; j++) if ((dockmask >> j & 1) && !(dockmask >> i & 1) && touching(&win[i], &win[j])) { dockmask |= 1 << i; again = 1; }
	} while (again);
	for (i = 0; i < W_COUNT; i++) { gx[i] = win[i].x; gy[i] = win[i].y; }
}
static void do_move(int w, int sx, int sy)
{
	int i, x = gx[w] + sx - wmx, y = gy[w] + sy - wmy;
	snap(w, &x, &y);
	if (x == win[w].x && y == win[w].y) return;
	for (i = 0; i < W_COUNT; i++) if (dockmask >> i & 1) { win[i].x = gx[i] + x - gx[w]; win[i].y = gy[i] + y - gy[w]; plat_layout(i); }
}

static void drag(int p, int x, int y)	/* the value under the pointer */
{
	if (p == P_POS) {
		if (win[W_MAIN].shade) seeking = (x - 227) * 219 / 12; else seeking = x - 16 - 14;
		if (seeking < 0) seeking = 0;
		if (seeking > 219) seeking = 219;
		draw_pos(); draw_time(0);
		{ char a[16], b[16], c[60]; long len = play_len();
		  mmss(a, (long)((double)seeking * len / 219)); mmss(b, len); sprintf(c, "Seek to: %s/%s (%d%%)", a, b, seeking * 100 / 219); ui_message(c); }
	} else if (p == P_VOL) set_vol((x - 107 - 7) * 100 / 51);
	else if (p == P_BAL) set_bal((x - 177 - 7 - 12) * 100 / 12);
	else if (p >= P_EQBAND && p <= P_EQEND) set_eq(p - P_EQBAND, 120 - (y - 38 - 5) * 240 / 52);
	else if (p == P_PLSB) {
		int n = win[W_PL].h - 58 - 18, t = y - 20 - dragoff;
		if (t < 0) t = 0;
		if (t > n) t = n;
		t = n > 0 ? (int)((long)t * pl_maxtop() / n) : 0;
		if (t != pl_top) pl_top = t;
		draw(W_PL);
	}
}

static int clutter(int y) { int i = (y - 25) / 8; return i < 0 ? 0 : i > 4 ? 4 : i; }

static int pop_at(int x, int y)
{
	int i, H = win[W_PL].h;
	for (i = 0; i < pops[popup].n; i++) if (in(x, y, pop_x(popup), H - 30 - 18 * (pops[popup].n - 1 - i), 22, 18)) return i;
	return -1;
}

void ui_mouse(int w, int what, int x, int y, int sx, int sy, int mods)
{
	int h = hit(w, x, y), i;
	if (popup >= 0 && what != M_UP && w == W_PL && what == M_MOVE) {
		i = pop_at(x, y);
		if (i != popsel) { popsel = i; draw(W_PL); flush(); }
		return;
	}
	if (popup >= 0 && (what == M_DOWN || what == M_UP)) {
		i = w == W_PL ? pop_at(x, y) : -1;
		if (what == M_UP && (i < 0 || (press_ >= P_PLMENU && press_ <= P_PLEND && i == pops[popup].n - 1))) { press_ = P_NONE; return; }	/* the click that opened it */
		h = popup; popup = -1; popsel = -1; press_ = P_NONE;
		draw(W_PL);
		if (i >= 0) pl_act(pops[h].act[i]);
		flush();
		return;
	}
	switch (what) {
	case M_RDOWN: ask(w == W_EQ ? ASK_PRESETS : ASK_MENU, w, x, y); break;
	case M_DBL:
		if (h == P_PLROW) { i = pl_top + (y - 21) / pl_rowh(); if (i < pl_n) pl_play(i); break; }
		if (h == P_MOVE && y < 14 && w != W_EQ) { shade(w); break; }
		/* fall through */
	case M_DOWN:
		press_ = h; press_w = w; inside = 1;
		if (h == P_MOVE) begin_move(w, sx, sy);
		else if (h == P_TIME) { set.remain = !set.remain; draw_time(1); draw_plstatus(); press_ = P_NONE; }
		else if (h == P_VIS) { set.vismode = (set.vismode + 1) % 3; visblank = 0; draw_vis(); press_ = P_NONE; }
		else if (h == P_POS && (play_state() == ST_STOP || play_len() <= 0)) press_ = P_NONE;
		else if (h == P_TITLE) { dragoff = x; scrolldrag = scrollx; }
		else if (h == P_CLUT) dragoff = clutter(y);
		else if (h == P_PLSIZE) { wmx = sx; wmy = sy; rw = plw; rh = plh; }
		else if (h == P_PLROW) {
			i = pl_top + (y - 21) / pl_rowh();
			if (i >= pl_n || i < 0) { for (i = 0; i < pl_n; i++) pl[i].sel = 0; }
			else if (mods & MOD_CTRL) { pl[i].sel = !pl[i].sel; pl_anchor = i; }
			else {
				int a = mods & MOD_SHIFT ? pl_anchor : i, b = i, k;
				if (a > b) { k = a; a = b; b = k; }
				for (k = 0; k < pl_n; k++) pl[k].sel = k >= a && k <= b;
				if (!(mods & MOD_SHIFT)) pl_anchor = i;
			}
			draw(W_PL);
		} else if (h >= P_PLMENU && h <= P_PLEND) { popup = h - P_PLMENU; popsel = pops[popup].n - 1; draw(W_PL); }
		else if (h == P_PLSB) {
			int ty = 20 + (pl_maxtop() ? (int)((long)pl_top * (win[W_PL].h - 76) / pl_maxtop()) : 0);
			dragoff = y >= ty && y < ty + 18 ? y - ty : 9;
			drag(h, x, y);
		} else drag(h, x, y);
		break;
	case M_MOVE:
		if (!press_ || w != press_w) return;
		if (press_ == P_MOVE) { do_move(w, sx, sy); return; }
		if (press_ == P_PLSIZE) {
			int k = set.dbl ? 2 : 1, cx = rw + (sx - wmx) / k, cy = rh + (sy - wmy) / k;
			cx = 275 + (cx < 275 ? 0 : (cx - 275 + 12) / 25 * 25); cy = 116 + (cy < 116 ? 0 : (cy - 116 + 14) / 29 * 29);
			if (cx != plw || cy != plh) { plw = cx; plh = cy; resize(W_PL, plw, plh); }
			break;
		}
		if (press_ == P_TITLE) {
			int n = ((int)strlen(lasttitle) + 7) * 5;
			if (n > 154 + 35) { scrollx = ((scrolldrag + dragoff - x) % n + n) % n; titlet = plat_ms(); draw_songtitle(0); }
			break;
		}
		if (press_ == P_CLUT) { if (clutter(y) != dragoff) { dragoff = clutter(y); draw_buttons(); } break; }
		if (press_ == P_POS || press_ == P_VOL || press_ == P_BAL || press_ == P_PLSB || (press_ >= P_EQBAND && press_ <= P_EQEND)) { drag(press_, x, y); break; }
		i = h == press_;
		if (i == inside) return;
		inside = i;
		if (w == W_MAIN) draw_title(), draw_buttons(), draw_time(1); else draw(w);
		break;
	case M_UP: {
		int p = press_, was = inside && (h == p || p == P_CLUT), k = dragoff;
		if (!p || w != press_w) return;
		press_ = P_NONE; inside = 0;
		if (p == P_MOVE) return;
		if (p == P_POS) { long t = (long)((double)seeking * play_len() / 219); seeking = -1; msg[0] = 0; play_seek(t); draw_pos(); draw_time(1); draw_songtitle(1); }
		else if (p == P_CLUT) {
			draw_buttons();
			if (in(x, y, 10, 22, 8, 43)) {
				if (k == 0) ask(ASK_MENU, W_MAIN, 18, 25);
				else if (k == 1) ui_message("Always on top isn't there yet");
				else if (k == 2) ask(ASK_INFO, W_MAIN, 0, 0);
				else if (k == 3) ui_key('d', MOD_CTRL);
				else { set.vismode = (set.vismode + 1) % 3; visblank = 0; draw_vis(); }
			}
		} else if (was && p < P_POS) act(p, w);
		else if (was && (p == P_EQON || p == P_EQAUTO || p == P_EQPRE)) act(p, w);
		if (!win[w].open) break;
		if (w == W_MAIN) { draw_title(); draw_buttons(); draw_sliders(); draw_pos(); draw_time(1); visblank = 0; draw_vis(); } else draw(w);
		break; }
	}
	flush();
}

/* ------------------------------------------------------------------ keys: Winamp's own */
static void sel_move(int d)
{
	int i, at = -1;
	for (i = 0; i < pl_n; i++) if (pl[i].sel) { at = i; if (d < 0) break; }
	if (!pl_n) return;
	at = at < 0 ? (pl_cur >= 0 ? pl_cur : 0) : at + d;
	if (at < 0) at = 0;
	if (at >= pl_n) at = pl_n - 1;
	for (i = 0; i < pl_n; i++) pl[i].sel = i == at;
	pl_anchor = at; pl_show(at);
	draw(W_PL);
}

/* move the selected songs one row up or down */
static void sel_shift(int d)
{
	int i, n = 0;
	struct track t;
	if (!pl_n || pl[d < 0 ? 0 : pl_n - 1].sel) return;
	for (i = d < 0 ? 1 : pl_n - 2; i >= 0 && i < pl_n; i -= d) if (pl[i].sel) {
		t = pl[i]; pl[i] = pl[i + d]; pl[i + d] = t; n = i + d;
		if (pl_cur == i) pl_cur = i + d; else if (pl_cur == i + d) pl_cur = i;
	}
	pl_show(n); draw(W_PL);
}

static void skip_time(long d)
{
	long t;
	if (play_state() == ST_STOP) return;
	t = play_pos() + d;
	if (t < play_len()) { play_seek(t < 0 ? 0 : t); draw_time(0); draw_pos(); }
}

static void jump_by(int d)
{
	int i = pl_cur + d;
	if (pl_n) pl_play(i < 0 ? 0 : i >= pl_n ? pl_n - 1 : i);
}

static int key_ctrl(int k, int shift, int inpl)
{
	int i;
	switch (k) {
	case 'd':
		set.dbl = !set.dbl;
		for (i = 0; i < W_COUNT; i++) {	/* the others keep their place beside the main window */
			int dx = win[i].x - win[W_MAIN].x, dy = win[i].y - win[W_MAIN].y;
			win[i].x = win[W_MAIN].x + (set.dbl ? dx * 2 : dx / 2); win[i].y = win[W_MAIN].y + (set.dbl ? dy * 2 : dy / 2);
			plat_layout(i);
		}
		ui_redraw();
		break;
	case 'w': shade(inpl ? W_PL : W_MAIN); break;
	case 't': set.remain = !set.remain; draw_time(1); draw_plstatus(); break;
	case 'z': pl_play(0); break;
	case 'b': pl_play(pl_n - 1); break;
	case 'v': if (play_state() != ST_STOP) { stopafter = !stopafter; ui_message(stopafter ? "Stop after this song" : "Play on after this song"); } break;
	case 'l': ask(ASK_URL, W_MAIN, 136, 89); break;
	case 'j': if (play_state() != ST_STOP) ask(ASK_JUMPTIME, W_MAIN, 0, 0); break;
	case 'a': if (inpl) pl_act(112); break;
	case 'i': if (inpl) pl_act(110); break;
	case 'n': if (inpl) pl_act(130); break;
	case 'o': if (inpl) pl_act(ASK_LOADLIST); break;
	case 's': if (inpl) pl_act(ASK_SAVELIST); break;
	case KEY_DEL: if (inpl) pl_act(shift ? 100 : 101); break;
	default: return 0;
	}
	return 1;
}

static int key_alt(int k, int inpl)
{
	switch (k) {
	case 'g': act(P_EQ, W_MAIN); break;
	case 'e': act(P_PLB, W_MAIN); break;
	case 'f': ask(ASK_MENU, W_MAIN, 6, 12); break;
	case 's': ask(ASK_SKIN, W_MAIN, 6, 12); break;
	case '3': ask(ASK_INFO, inpl ? W_PL : W_MAIN, 0, 0); break;
	case KEY_UP: if (inpl) sel_shift(-1); break;
	case KEY_DOWN: if (inpl) sel_shift(1); break;
	default: return 0;
	}
	return 1;
}

/* the equalizer's own keys: the row 1..0 raises the bands, Q..P lowers them, ` and Tab the preamp */
static int key_eq(int k)
{
	static const char up[] = "`1234567890", down[] = "\tqwertyuiop";
	const char *p;
	if (k <= 0 || k > 255) return 0;
	if ((p = strchr(up, k)) != 0) set_eq((int)(p - up), set.eq[p - up] + 10);
	else if ((p = strchr(down, k)) != 0) set_eq((int)(p - down), set.eq[p - down] - 10);
	else if (k == 'n') act(P_EQON, W_EQ);
	else if (k == 'a') act(P_EQAUTO, W_EQ);
	else if (k == 's') act(P_EQPRE, W_EQ);
	else return 0;
	return 1;
}

int ui_key(int k, int mods)
{
	int inpl = win[W_PL].open && win[W_PL].active, i, done = 1;
	if (popup >= 0) { popup = -1; draw(W_PL); flush(); if (k == 27) return 1; }
	if (k < 256) k = tolower(k);
	if (mods & (MOD_ALT | MOD_CTRL)) {
		done = mods & MOD_ALT ? key_alt(k, inpl) : key_ctrl(k, mods & MOD_SHIFT, inpl);
		flush();
		return done;
	}
	if (win[W_EQ].open && win[W_EQ].active && key_eq(k)) { flush(); return 1; }
	switch (k) {
	case 'z': case KEY_PAD0 + 4: act(P_PREV, W_MAIN); break;
	case 'x': case KEY_PAD0 + 5: act(P_PLAY, W_MAIN); break;
	case 'c': act(P_PAUSE, W_MAIN); break;
	case 'v':
		if ((mods & MOD_SHIFT) && play_state() == ST_PLAY) { if (!fadet) { fadet = plat_ms(); if (!fadet) fadet = 1; } }
		else act(P_STOP, W_MAIN);
		break;
	case 'b': case KEY_PAD0 + 6: act(P_NEXT, W_MAIN); break;
	case 'l': if (mods & MOD_SHIFT) ask(ASK_DIR, W_MAIN, 136, 89); else if (inpl) pl_act(ASK_FILES); else act(P_EJECT, W_MAIN); break;
	case KEY_PAD0: act(P_EJECT, W_MAIN); break;
	case KEY_PAD0 + 1: jump_by(-10); break;
	case KEY_PAD0 + 3: jump_by(10); break;
	case KEY_PAD0 + 7: skip_time(-5000); break;
	case KEY_PAD0 + 9: skip_time(5000); break;
	case KEY_PAD0 + 8: set_vol(set.vol + 2); break;
	case KEY_PAD0 + 2: set_vol(set.vol - 2); break;
	case 'j': if (pl_n) ask(ASK_JUMP, W_MAIN, 0, 0); break;
	case 's': act(P_SHUF, W_MAIN); break;
	case 'r': act(P_REP, W_MAIN); break;
	case 'g': act(P_EQ, W_MAIN); break;
	case 'e': act(P_PLB, W_MAIN); break;
	case KEY_UP: if (inpl) sel_move(-1); else set_vol(set.vol + 2); break;
	case KEY_DOWN: if (inpl) sel_move(1); else set_vol(set.vol - 2); break;
	case KEY_PGUP: if (inpl) sel_move(-pl_rows()); break;
	case KEY_PGDN: if (inpl) sel_move(pl_rows()); break;
	case KEY_HOME: if (inpl) sel_move(-pl_n); break;
	case KEY_END: if (inpl) sel_move(pl_n); break;
	case KEY_LEFT: skip_time(-5000); break;
	case KEY_RIGHT: skip_time(5000); break;
	case KEY_DEL: if (inpl) pl_act(102); break;
	case KEY_ENTER: if (inpl) for (i = 0; i < pl_n; i++) if (pl[i].sel) { pl_play(i); break; } break;
	case KEY_F1: ask(ASK_ABOUT, W_MAIN, 0, 0); break;
	default: done = 0;
	}
	flush();
	return done;
}

/* ------------------------------------------------------------------ the clock */
void ui_tick(void)
{
	static unsigned long lasts, lastv, lastp;
	static int scan;
	unsigned long t = plat_ms();
	int st = play_state(), i;
	if (fadet) {			/* three seconds, then stop */
		long f = (long)(t - fadet);
		if (st == ST_STOP) fade_end();
		else if (f >= 3000) { play_stop(); fade_end(); draw_buttons(); draw_status(0); draw_time(1); draw_pos(); st = ST_STOP; }
		else play_volume((int)(set.vol * (3000 - f) / 3000), set.bal);
	}
	if (msg[0] && press_ < P_POS && t - msgt > 1500) msg[0] = 0;
	draw_status(0);
	draw_time(0);
	if (st != ST_STOP && seeking < 0) {
		long len = play_len();
		int x = len > 0 ? (int)((double)play_pos() * (win[W_MAIN].shade ? 13 : 219) / len) : 0;
		if (x != lastthumb) draw_pos();
	}
	if (press_ != P_TITLE && t - titlet > 2000 && t - lasts >= 200 && strlen(lasttitle) * 5 > 154) { scrollx = (scrollx + 5) % (((int)strlen(lasttitle) + 7) * 5); lasts = t; }
	draw_songtitle(0);
	if (t - lastv >= 60) { draw_vis(); lastv = t; }
	if (win[W_PL].open && t - lastp >= 1000) { draw_plstatus(); lastp = t; }
	/* look up one title or length a tick while there are any left */
	if (press_ != P_MOVE) for (i = 0; i < 50 && pl_n; i++) {
		if (++scan >= pl_n) scan = 0;
		if (!pl[scan].probed) { probe(scan); if (win[W_PL].open && scan >= pl_top && scan < pl_top + pl_rows()) draw(W_PL); break; }
	}
	flush();
}
