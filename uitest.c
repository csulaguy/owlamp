/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* uitest.c - Linux only: run the interface without a system or sound and write pictures.
       uitest OUT.ppm SKIN [events]   events: d/u/m/D/R w x y   k key   c key(ctrl)   t n(ticks)   s skin */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ui.h"
static int st, dbl_; static long pos = 83000, len_ = 214000; static unsigned long ms = 1000;
int  play_open(const char *p) { st = ST_PLAY; pos = 0; printf("open %s\n", p); return strstr(p, "bad") != 0; }
void play_pause(int on) { st = on ? ST_PAUSE : ST_PLAY; }
void play_stop(void) { st = ST_STOP; }
void play_seek(long m) { pos = m; printf("seek %ld\n", m); }
void play_volume(int v, int b) { (void)v; (void)b; }
void play_eq(int on, const int *d) { (void)on; (void)d; }
int  play_state(void) { return st; }
long play_pos(void) { return pos; }
long play_len(void) { return st ? len_ : 0; }
void play_format(int *k, int *h, int *c) { *k = 128; *h = 44; *c = 2; }
int  play_wave(short *m, int n) { int i; for (i = 0; i < n; i++) m[i] = (short)(9000 * sin(i * .05) + 5000 * sin(i * .31) + 2500 * sin(i * 1.1) + rand() % 1500); return 1; }
void plat_ask(int what, int w, int x, int y) { printf("ask %d win %d at %d,%d\n", what, w, x, y); }
void plat_layout(int w) { (void)w; }
void plat_paint(int w) { (void)w; }
void plat_minimize(void) { printf("minimize\n"); }
void plat_quit(void) { printf("quit\n"); }
void plat_screen(int *w, int *h) { *w = 800; *h = 600; }
unsigned long plat_ms(void) { return ms; }
int  plat_probe(const char *p, long *m, char *t, int n) { (void)p; (void)t; (void)n; *m = -1; return -1; }
int main(int argc, char **argv)
{
	static const char *nm[] = { "The Night Shift - Hoot", "Strigidae - Barn Dance", "Tufted - Silent Wings", "The Night Shift - Three A.M.", "Strigidae - Pellets", "a file without tags" };
	int i, c, x, y;
	FILE *f;
	skin_init();
	uifont.h = 9;
	for (c = 33; c < 127; c++) {	/* the skin's own letters stand in for a system font */
		static const char *row[2] = { "ABCDEFGHIJKLMNOPQRSTUVWXYZ\"@", "0123456789\1.:()-'!_+\\/[]^&%,=$#" };
		int u = c >= 'a' && c <= 'z' ? c - 32 : c, r;
		for (r = 0; r < 2; r++) { const char *p = strchr(row[r], u); if (p) for (y = 0; y < 6; y++) for (x = 0; x < 5; x++)
			if (PIX(&skin.s[S_TEXT], (int)(p - row[r]) * 5 + x, r * 6 + y)[2] > 128) uifont.rows[c][y + 1] |= 0x8000 >> x; }
		uifont.w[c] = 6;
	}
	uifont.w[' '] = 4;
	set.vol = 75; set.eq_on = 1;
	for (i = 0; i < 11; i++) set.eq[i] = (int)(90 * sin(i * .8));
	win[W_MAIN].x = 5; win[W_MAIN].y = 5; win[W_EQ].x = 5; win[W_EQ].y = 121; win[W_PL].x = 280; win[W_PL].y = 5;
	win[W_EQ].open = win[W_PL].open = 1;
	ui_init();
	ui_open(W_EQ, 1); ui_open(W_PL, 1);
	for (i = 0; i < 6; i++) { char b[200]; FILE *g = fopen("/tmp/x.m3u", "w"); fprintf(g, i < 5 ? "#EXTINF:%d,%s\nC:\\x%d.mp3\n" : "%.0d%.0s/song name%d.mp3\n", i < 5 ? 150 + 31 * i : 0, nm[i], i); fclose(g); strcpy(b, "/tmp/x.m3u"); pl_add(b); }
	remove("/tmp/x.m3u");
	pl_play(1); pos = 83000; pl[3].sel = 1;
	ui_skin(argc > 2 ? argv[2] : "");
	for (i = 3; i < argc; i++) {
		char e = argv[i][0];
		if (e == 't') { int n = atoi(argv[++i]); while (n--) { ms += 50; if (st == ST_PLAY) pos += 50; ui_tick(); } }
		else if (e == 'k' || e == 'c' || e == 'a' || e == 'h') { const char *k = argv[++i]; ui_key(k[1] ? atoi(k) : k[0], e == 'c' ? MOD_CTRL : e == 'a' ? MOD_ALT : e == 'h' ? MOD_SHIFT : 0); }
		else if (e == 's') ui_skin(argv[++i]);
		else if (e == 'A') { int w = atoi(argv[++i]); for (x = 0; x < W_COUNT; x++) ui_active(x, x == w); }
		else if (e == 'E') ui_track_ended();
		else { int w = atoi(argv[i + 1]); x = atoi(argv[i + 2]); y = atoi(argv[i + 3]); i += 3;
			ui_mouse(w, e == 'd' ? M_DOWN : e == 'u' ? M_UP : e == 'm' ? M_MOVE : e == 'D' ? M_DBL : M_RDOWN, x, y, win[w].x + x, win[w].y + y, 0); }
	}
	for (i = 0; i < W_COUNT; i++) printf("win %d open %d at %d,%d size %dx%d\n", i, win[i].open, win[i].x, win[i].y, win[i].w, win[i].h);
	for (i = 0; i < 11; i++) printf("%d ", set.eq[i]); printf("eq on %d auto %d; order ", set.eq_on, set.eq_auto);
	for (i = 0; i < pl_n; i++) printf("%s%s ", pl[i].title ? pl[i].title : pl[i].path, pl[i].sel ? "*" : "");
	printf("\nstate %d vol %d bal %d cur %d n %d dbl %d skin %s\n", st, set.vol, set.bal, pl_cur, pl_n, set.dbl, skin.name); (void)dbl_;
	{	Img o; img_new(&o, 700, 420); img_fill(&o, 0, 0, 700, 420, RGB_(0, 128, 128));
		for (i = 0; i < W_COUNT; i++) if (win[i].open) img_blit(&o, win[i].x, win[i].y, &win[i].im, 0, 0, win[i].w, win[i].h);
		if (!(f = fopen(argv[1], "wb"))) return 1;
		fprintf(f, "P6 700 420 255\n");
		for (y = 0; y < 420; y++) for (x = 0; x < 700; x++) { unsigned char *p = PIX(&o, x, y); fputc(p[2], f); fputc(p[1], f); fputc(p[0], f); }
		fclose(f); }
	return 0;
}
