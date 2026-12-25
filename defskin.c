/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* defskin.c - the built-in skin, drawn at startup so that no bitmap has to be shipped.
   Our own design; only the layout of the sheets follows the classic skin format. */
#include <string.h>
#include "skin.h"

#define BODY	RGB_(44, 50, 66)
#define LIGHT	RGB_(92, 102, 128)
#define DARK	RGB_(18, 21, 30)
#define LCD	RGB_(8, 12, 16)
#define AMBER	RGB_(255, 176, 48)
#define DIM	RGB_(110, 80, 34)
#define FACE	RGB_(74, 83, 106)
#define INK	RGB_(214, 222, 238)
#define GREY	RGB_(128, 138, 160)

/* 5x6 characters, one string of rows each: bit 4 = left */
static const struct { char c; unsigned char r[5]; } glyph[] = {
	{'A',{14,17,31,17,17}},{'B',{30,17,30,17,30}},{'C',{15,16,16,16,15}},{'D',{30,17,17,17,30}},{'E',{31,16,30,16,31}},{'F',{31,16,30,16,16}},
	{'G',{15,16,19,17,15}},{'H',{17,17,31,17,17}},{'I',{14,4,4,4,14}},{'J',{1,1,1,17,14}},{'K',{17,18,28,18,17}},{'L',{16,16,16,16,31}},
	{'M',{17,27,21,17,17}},{'N',{17,25,21,19,17}},{'O',{14,17,17,17,14}},{'P',{30,17,30,16,16}},{'Q',{14,17,21,18,13}},{'R',{30,17,30,18,17}},
	{'S',{15,16,14,1,30}},{'T',{31,4,4,4,4}},{'U',{17,17,17,17,14}},{'V',{17,17,17,10,4}},{'W',{17,17,21,27,17}},{'X',{17,10,4,10,17}},
	{'Y',{17,10,4,4,4}},{'Z',{31,2,4,8,31}},{'"',{10,10,0,0,0}},{'@',{14,21,23,16,14}},
	{'0',{14,19,21,25,14}},{'1',{4,12,4,4,14}},{'2',{30,1,14,16,31}},{'3',{30,1,14,1,30}},{'4',{18,18,31,2,2}},{'5',{31,16,30,1,30}},
	{'6',{14,16,30,17,14}},{'7',{31,1,2,4,4}},{'8',{14,17,14,17,14}},{'9',{14,17,15,1,14}},{'\1',{0,0,0,0,21}},{'.',{0,0,0,0,4}},{':',{0,4,0,4,0}},
	{'(',{2,4,4,4,2}},{')',{8,4,4,4,8}},{'-',{0,0,14,0,0}},{'\'',{4,4,0,0,0}},{'!',{4,4,4,0,4}},{'_',{0,0,0,0,31}},{'+',{0,4,14,4,0}},
	{'\\',{16,8,4,2,1}},{'/',{1,2,4,8,16}},{'[',{6,4,4,4,6}},{']',{12,4,4,4,12}},{'^',{4,10,0,0,0}},{'&',{8,20,13,18,13}},{'%',{25,2,4,8,19}},
	{',',{0,0,0,4,8}},{'=',{0,14,0,14,0}},{'$',{15,20,14,5,30}},{'#',{10,31,10,31,10}},{'?',{14,1,6,0,4}},{'*',{21,14,31,14,21}},{0,{0}} };

static void ch(Img *d, int x, int y, char c, Rgb col)
{
	int i, r, b;
	for (i = 0; glyph[i].c; i++) if (glyph[i].c == c)
		for (r = 0; r < 5; r++) for (b = 0; b < 5; b++) if (glyph[i].r[r] >> (4 - b) & 1) img_fill(d, x + b, y + r, 1, 1, col);
}
static void str(Img *d, int x, int y, const char *s, Rgb c) { for (; *s; s++, x += 6) ch(d, x, y, *s, c); }

static void bevel(Img *d, int x, int y, int w, int h, Rgb face, int down)
{
	img_fill(d, x, y, w, h, face);
	img_fill(d, x, y, w, 1, down ? DARK : LIGHT); img_fill(d, x, y, 1, h, down ? DARK : LIGHT);
	img_fill(d, x, y + h - 1, w, 1, down ? LIGHT : DARK); img_fill(d, x + w - 1, y, 1, h, down ? LIGHT : DARK);
}
static void button(Img *d, int x, int y, int w, int h, int down) { bevel(d, x, y, w, h, down ? RGB_(56, 63, 82) : FACE, down); }

/* a little owl, 11x9 */
static void owl(Img *d, int x, int y, Rgb c)
{
	static const unsigned short r[9] = { 0x401, 0x603, 0x7ff, 0x673, 0x525, 0x673, 0x7df, 0x3fe, 0x1fc };
	int i, j;
	for (i = 0; i < 9; i++) for (j = 0; j < 11; j++) if (r[i] >> (10 - j) & 1) img_fill(d, x + j, y + i, 1, 1, c);
}

static void bar(Img *d, int x, int y, int w, int h, const char *t, int act)
{
	int tw = (int)strlen(t) * 6, i, c = x + w / 2;
	bevel(d, x, y, w, h, BODY, 0);
	for (i = 0; i < 3; i++) {
		img_fill(d, x + 18, y + 4 + 2 * i, c - tw / 2 - 6 - x - 18, 1, act ? AMBER : GREY);
		img_fill(d, c + tw / 2 + 5, y + 4 + 2 * i, x + w - 36 - (c + tw / 2 + 5), 1, act ? AMBER : GREY);
	}
	str(d, c - tw / 2, y + 4, t, act ? INK : GREY);
	owl(d, x + 5, y + 3, act ? AMBER : GREY);
}

static void sym9(Img *d, int x, int y, int what, int down)	/* 9x9 title buttons */
{
	button(d, x, y, 9, 9, down);
	if (what == 0) img_fill(d, x + 3, y + 3, 3, 3, INK);
	if (what == 1) img_fill(d, x + 2, y + 6, 5, 1, INK);
	if (what == 2) { int i; for (i = 0; i < 5; i++) { img_fill(d, x + 2 + i, y + 2 + i, 1, 1, INK); img_fill(d, x + 6 - i, y + 2 + i, 1, 1, INK); } }
	if (what == 3) img_fill(d, x + 2, y + 2, 5, 2, INK);
	if (what == 4) bevel(d, x + 2, y + 2, 5, 5, INK, 0);
}

static void tri(Img *d, int x, int y, int h, int left, Rgb c)
{
	int i, n = h / 2 + 1;
	for (i = 0; i < n; i++) img_fill(d, left ? x + n - 1 - i : x + i, y + i, 1, h - 2 * i, c);
}
static void transport(Img *d, int x, int y, int k, Rgb c)	/* 9 high */
{
	if (k == 0) { img_fill(d, x, y, 2, 9, c); tri(d, x + 3, y, 9, 1, c); }
	if (k == 1) tri(d, x + 2, y, 9, 0, c);
	if (k == 2) { img_fill(d, x, y, 3, 9, c); img_fill(d, x + 5, y, 3, 9, c); }
	if (k == 3) img_fill(d, x, y, 9, 9, c);
	if (k == 4) { tri(d, x, y, 9, 0, c); img_fill(d, x + 6, y, 2, 9, c); }
	if (k == 5) { int i; for (i = 0; i < 5; i++) img_fill(d, x + 4 - i, y + i, 1 + 2 * i, 1, c); img_fill(d, x, y + 6, 9, 2, c); }
}

static void digit(Img *d, int x, int v, Rgb on, Rgb off)	/* 9x13, seven segments */
{
	static const unsigned char seg[12] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0, 0x40 };
	int s = seg[v];
#define C(n) ((s >> n & 1) ? on : off)
	img_fill(d, x + 2, 0, 5, 1, C(0)); img_fill(d, x + 7, 1, 1, 5, C(1)); img_fill(d, x + 7, 7, 1, 5, C(2));
	img_fill(d, x + 2, 12, 5, 1, C(3)); img_fill(d, x + 1, 7, 1, 5, C(4)); img_fill(d, x + 1, 1, 1, 5, C(5)); img_fill(d, x + 2, 6, 5, 1, C(6));
}

static Rgb heat(int i, int n)	/* green to red */
{
	return i * 2 < n ? RGB_(60 + 390 * i / n, 200, 70) : RGB_(255, 200 - 280 * (i - n / 2) / n, 60);
}

void defskin_draw(struct skin *k)
{
	static const char *clut = "OAIDV";
	static const char *row[3] = { "ABCDEFGHIJKLMNOPQRSTUVWXYZ\"@   ", "0123456789\1.:()-'!_+\\/[]^&%,=$#", "AOA?*" };
	Img *d;
	int i, j, x, y;
	/* main */
	d = &k->s[S_MAIN]; img_new(d, 275, 116);
	bevel(d, 0, 0, 275, 116, BODY, 0);
	bevel(d, 9, 20, 91, 46, LCD, 1);
	bevel(d, 107, 24, 159, 13, LCD, 1);
	bevel(d, 107, 41, 20, 10, LCD, 1); str(d, 128, 43, "KBPS", GREY);
	bevel(d, 152, 41, 16, 10, LCD, 1); str(d, 170, 43, "KHZ", GREY);
	img_fill(d, 74, 30, 2, 2, AMBER); img_fill(d, 74, 35, 2, 2, AMBER);
	bevel(d, 15, 71, 250, 12, DARK, 1);
	owl(d, 252, 92, AMBER);
	/* title bars and their buttons */
	d = &k->s[S_TITLEBAR]; img_new(d, 344, 87);
	bar(d, 27, 0, 275, 14, "OWLAMP", 1); bar(d, 27, 15, 275, 14, "OWLAMP", 0);
	for (i = 0; i < 2; i++) {
		y = i ? 42 : 29;
		bevel(d, 27, y, 275, 14, BODY, 0); owl(d, 32, y + 3, i ? GREY : AMBER);
		str(d, 27 + 22, y + 4, "OWLAMP", i ? GREY : INK);
		bevel(d, 27 + 78, y + 3, 40, 8, LCD, 1); bevel(d, 27 + 126, y + 3, 33, 9, LCD, 1);
		img_fill(d, 27 + 144, y + 5, 1, 1, AMBER); img_fill(d, 27 + 144, y + 8, 1, 1, AMBER);
		for (j = 0; j < 6; j++) {
			x = 27 + 169 + j * 10 - (j > 3);
			if (j == 0) { img_fill(d, x, y + 5, 1, 5, INK); tri(d, x + 2, y + 5, 5, 1, INK); }
			if (j == 1) tri(d, x + 2, y + 5, 5, 0, INK);
			if (j == 2) { img_fill(d, x + 1, y + 5, 2, 5, INK); img_fill(d, x + 4, y + 5, 2, 5, INK); }
			if (j == 3) img_fill(d, x + 1, y + 5, 5, 5, INK);
			if (j == 4) { tri(d, x + 1, y + 5, 5, 0, INK); img_fill(d, x + 5, y + 5, 1, 5, INK); }
			if (j == 5) { img_fill(d, x + 3, y + 5, 1, 1, INK); img_fill(d, x + 2, y + 6, 3, 1, INK); img_fill(d, x + 1, y + 7, 5, 1, INK); img_fill(d, x + 1, y + 9, 5, 1, INK); }
		}
	}
	for (i = 0; i < 2; i++) {
		sym9(d, 0, 9 * i, 0, i); sym9(d, 9, 9 * i, 1, i); sym9(d, 18, 9 * i, 2, i);
		sym9(d, 9 * i, 18, 3, i); sym9(d, 9 * i, 27, 4, i);
	}
	bevel(d, 0, 36, 17, 7, LCD, 1);
	for (i = 0; i < 3; i++) img_fill(d, 17 + 3 * i, 36, 3, 7, AMBER);
	for (j = 0; j < 7; j++) {	/* normal, disabled, then one per pressed letter */
		x = j < 2 ? 304 + 8 * j : 304 + 8 * (j - 2); y = j < 2 ? 0 : 44;
		bevel(d, x, y, 8, 43, BODY, 1);
		for (i = 0; i < 5; i++) if (j != 1) ch(d, x + 2, y + 3 + 8 * i, clut[i], j - 2 == i ? AMBER : GREY);
	}
	/* transport */
	d = &k->s[S_CBUTTONS]; img_new(d, 136, 36);
	for (j = 0; j < 2; j++) for (i = 0; i < 6; i++) {
		int w = i < 4 ? 23 : 22, h = i == 5 ? 16 : 18;
		x = i < 5 ? 23 * i : 114; y = j * (i == 5 ? 16 : 18);
		button(d, x, y, w, h, j);
		transport(d, x + 7 + j, y + (h - 9) / 2 + j, i, i == 1 ? AMBER : INK);
	}
	/* shuffle, repeat, EQ, PL */
	d = &k->s[S_SHUFREP]; img_new(d, 92, 85);
	for (i = 0; i < 4; i++) {
		button(d, 0, 15 * i, 28, 15, i & 1); str(d, 5, 15 * i + 5, "REP", i > 1 ? AMBER : GREY);
		button(d, 28, 15 * i, 47, 15, i & 1); str(d, 28 + 6, 15 * i + 5, "SHUFFLE" + 0, i > 1 ? AMBER : GREY);
		x = (i & 1) * 46; y = 61 + 12 * (i >> 1);
		button(d, x, y, 23, 12, i & 1); str(d, x + 6, y + 4, "EQ", i > 1 ? AMBER : GREY);
		button(d, x + 23, y, 23, 12, i & 1); str(d, x + 29, y + 4, "PL", i > 1 ? AMBER : GREY);
	}
	d = &k->s[S_MONOSTER]; img_new(d, 56, 24);
	for (i = 0; i < 2; i++) {
		img_fill(d, 0, 12 * i, 56, 12, BODY);
		str(d, 2, 12 * i + 3, "STER", i ? RGB_(80, 88, 108) : AMBER); str(d, 31, 12 * i + 3, "MONO", i ? RGB_(80, 88, 108) : AMBER);
	}
	d = &k->s[S_PLAYPAUS]; img_new(d, 42, 9);
	img_fill(d, 0, 0, 42, 9, LCD);
	tri(d, 2, 0, 9, 0, AMBER); img_fill(d, 10, 1, 3, 7, AMBER); img_fill(d, 15, 1, 3, 7, AMBER); img_fill(d, 19, 1, 7, 7, AMBER);
	img_fill(d, 36, 2, 2, 5, RGB_(80, 220, 90)); img_fill(d, 39, 2, 2, 5, RGB_(230, 60, 50));
	/* time digits */
	d = &k->s[S_NUMBERS]; img_new(d, 99, 13); img_fill(d, 0, 0, 99, 13, LCD);
	for (i = 0; i < 11; i++) digit(d, 9 * i, i, AMBER, RGB_(26, 24, 20));
	d = &k->s[S_NUMS_EX]; img_new(d, 108, 13); img_fill(d, 0, 0, 108, 13, LCD);
	for (i = 0; i < 12; i++) digit(d, 9 * i, i, AMBER, RGB_(26, 24, 20));
	/* sliders */
	d = &k->s[S_POSBAR]; img_new(d, 307, 10);
	img_fill(d, 0, 0, 248, 10, DARK); img_fill(d, 4, 4, 240, 1, DIM);
	for (i = 0; i < 2; i++) { button(d, 248 + 30 * i, 0, 29, 10, i); for (j = 0; j < 3; j++) img_fill(d, 258 + 30 * i + 4 * j, 3, 1, 4, INK); }
	for (j = 0; j < 2; j++) {
		d = &k->s[j ? S_BALANCE : S_VOLUME]; img_new(d, 68, 433);
		img_fill(d, 0, 0, 68, 433, BODY);
		for (i = 0; i < 28; i++) bevel(d, j ? 9 : 0, 15 * i + 3, j ? 38 : 68, 7, heat(i, 28), 1);
		for (i = 0; i < 2; i++) button(d, i ? 0 : 15, 422, 14, 11, i);
		img_fill(d, 21, 425, 2, 5, INK); img_fill(d, 6, 425, 2, 5, INK);
	}
	/* small text */
	d = &k->s[S_TEXT]; img_new(d, 155, 18); img_fill(d, 0, 0, 155, 18, LCD);
	for (j = 0; j < 3; j++) for (i = 0; row[j][i]; i++) ch(d, 5 * i, 6 * j, row[j][i], AMBER);
	/* equalizer */
	d = &k->s[S_EQMAIN]; img_new(d, 275, 315); img_fill(d, 0, 0, 275, 315, BODY);
	bevel(d, 0, 0, 275, 116, BODY, 0);
	bevel(d, 85, 16, 115, 21, LCD, 1);
	{	static const char *f[11] = { "PRE", "60", "170", "310", "600", "1K", "3K", "6K", "12K", "14K", "16K" };
		for (i = 0; i < 11; i++) {
			x = i ? 60 + 18 * i : 21;
			str(d, x + 8 - (int)strlen(f[i]) * 3, 105, f[i], GREY);
		}
		str(d, 41, 40, "+12DB", GREY); str(d, 47, 67, "0DB", GREY); str(d, 41, 95, "-12DB", GREY); }
	for (i = 0; i < 2; i++) sym9(d, 0, 116 + 9 * i, 2, i);
	bar(d, 0, 134, 275, 14, "EQUALIZER", 1); bar(d, 0, 149, 275, 14, "EQUALIZER", 0);
	for (i = 0; i < 4; i++) {	/* off, on, off pressed, on pressed */
		x = 10 + 59 * i;
		button(d, x, 119, 26, 12, i > 1); str(d, x + 7, 123, "ON", i & 1 ? AMBER : GREY);
		button(d, x + 26, 119, 33, 12, i > 1); str(d, x + 31, 123, "AUTO", i & 1 ? AMBER : GREY);
	}
	for (i = 0; i < 2; i++) { button(d, 224, 164 + 12 * i, 44, 12, i); str(d, 229, 168 + 12 * i, "PRESET", INK); button(d, 0, 164 + 12 * i, 11, 11, i); img_fill(d, 3, 169 + 12 * i, 5, 1, INK); }
	for (i = 0; i < 28; i++) {
		x = 13 + 15 * (i % 14); y = 164 + 65 * (i / 14);
		bevel(d, x + 4, y, 6, 63, heat(i > 13 ? i - 13 : 13 - i, 15), 1);
	}
	img_fill(d, 0, 294, 113, 19, LCD); img_fill(d, 0, 303, 113, 1, RGB_(40, 44, 50));
	for (i = 0; i < 19; i++) img_fill(d, 115, 294 + i, 1, 1, heat(i > 9 ? i - 9 : 9 - i, 10));
	img_fill(d, 0, 314, 113, 1, DIM);
	/* playlist frame */
	d = &k->s[S_PLEDIT]; img_new(d, 280, 186); img_fill(d, 0, 0, 280, 186, BODY);
	for (i = 0; i < 2; i++) {
		y = 21 * i;
		for (j = 0; j < 4; j++) {
			static const short px[4] = { 0, 26, 127, 153 }, pw[4] = { 25, 100, 25, 25 };
			img_fill(d, px[j], y, pw[j], 20, BODY); img_fill(d, px[j], y, pw[j], 1, LIGHT);
			if (j != 1) { int q; for (q = 0; q < 3; q++) img_fill(d, px[j] + (j ? 0 : 18), y + 5 + 2 * q, j == 2 ? 25 : j ? 2 : 7, 1, i ? GREY : AMBER); }
		}
		str(d, 26 + 26, y + 5, "PLAYLIST", i ? GREY : INK);
		owl(d, 5, y + 4, i ? GREY : AMBER); img_fill(d, 0, y, 1, 20, LIGHT); img_fill(d, 177, y, 1, 20, DARK);
		sym9(d, 153 + 4, y + 3, 3, 0); sym9(d, 153 + 14, y + 3, 2, 0);
	}
	img_fill(d, 0, 42, 1, 29, LIGHT); img_fill(d, 11, 42, 1, 29, DARK);
	img_fill(d, 31, 42, 1, 29, LIGHT); bevel(d, 35, 41, 10, 31, DARK, 1); img_fill(d, 35, 41, 10, 1, DARK); img_fill(d, 35, 71, 10, 1, DARK); img_fill(d, 50, 42, 1, 29, DARK);
	img_fill(d, 0, 41, 51, 1, BODY); img_fill(d, 0, 71, 51, 1, BODY);
	sym9(d, 52, 42, 2, 1); sym9(d, 62, 42, 3, 1);
	for (i = 0; i < 2; i++) { button(d, 52 + 9 * i, 53, 8, 18, i); img_fill(d, 54 + 9 * i, 61, 4, 1, INK); }
	img_fill(d, 72, 42, 25, 14, BODY); img_fill(d, 72, 42, 25, 1, LIGHT); img_fill(d, 72, 55, 25, 1, DARK); img_fill(d, 72, 42, 1, 14, LIGHT);
	img_fill(d, 72, 57, 25, 14, BODY); img_fill(d, 72, 57, 25, 1, LIGHT); img_fill(d, 72, 70, 25, 1, DARK);
	for (i = 0; i < 2; i++) { y = 42 + 15 * i; img_fill(d, 99, y, 50, 14, BODY); img_fill(d, 99, y, 50, 1, LIGHT); img_fill(d, 99, y + 13, 50, 1, DARK); sym9(d, 99 + 29, y + 3, 4, 0); sym9(d, 99 + 39, y + 3, 2, 0); }
	img_fill(d, 0, 72, 125, 38, BODY); img_fill(d, 0, 72, 1, 38, LIGHT); img_fill(d, 0, 109, 125, 1, DARK); img_fill(d, 11, 72, 114, 1, LIGHT);
	{	static const char *t[4] = { "ADD", "REM", "SEL", "MSC" };
		for (i = 0; i < 4; i++) { button(d, 14 + 29 * i, 80, 22, 18, 0); str(d, 16 + 29 * i, 86, t[i], INK); } }
	img_fill(d, 126, 72, 150, 38, BODY); img_fill(d, 126, 109, 150, 1, DARK); img_fill(d, 275, 72, 1, 38, DARK); img_fill(d, 126, 72, 131, 1, LIGHT);
	bevel(d, 126 + 5, 72 + 8, 94, 10, LCD, 1); bevel(d, 126 + 64, 72 + 21, 35, 10, LCD, 1); img_fill(d, 126 + 82, 72 + 24, 1, 1, AMBER); img_fill(d, 126 + 82, 72 + 27, 1, 1, AMBER);
	for (j = 0; j < 6; j++) {
		static const short tx[6] = { 6, 16, 25, 34, 43, 53 };
		x = 126 + tx[j]; y = 72 + 23;
		if (j == 0) { img_fill(d, x, y, 1, 5, INK); tri(d, x + 2, y, 5, 1, INK); }
		if (j == 1) tri(d, x, y, 5, 0, INK);
		if (j == 2) { img_fill(d, x, y, 2, 5, INK); img_fill(d, x + 3, y, 2, 5, INK); }
		if (j == 3) img_fill(d, x, y, 5, 5, INK);
		if (j == 4) { tri(d, x, y, 5, 0, INK); img_fill(d, x + 4, y, 1, 5, INK); }
		if (j == 5) { img_fill(d, x + 2, y, 1, 1, INK); img_fill(d, x + 1, y + 1, 3, 1, INK); img_fill(d, x, y + 2, 5, 1, INK); img_fill(d, x, y + 4, 5, 1, INK); }
	}
	button(d, 126 + 106, 80, 22, 18, 0); str(d, 126 + 108, 86, "LST", INK);
	for (i = 0; i < 4; i++) img_fill(d, 126 + 146 - 3 * i, 72 + 34 - 3 * (3 - i), 2, 2, LIGHT);
	img_fill(d, 179, 0, 25, 38, BODY); img_fill(d, 179, 0, 25, 1, LIGHT); img_fill(d, 179, 37, 25, 1, DARK);
	img_fill(d, 205, 0, 75, 38, BODY); img_fill(d, 205, 0, 75, 1, LIGHT); img_fill(d, 205, 37, 75, 1, DARK); bevel(d, 206, 10, 73, 17, LCD, 1);
	{	/* pop-up buttons: x of the group, then the texts from the top row down */
		static const struct { short x; const char *t[4]; } m[5] = { { 0, { "URL", "DIR", "FIL", 0 } }, { 54, { "ALL", "CRP", "SEL", "MSC" } },
			{ 104, { "INV", "NON", "ALL", 0 } }, { 154, { "SRT", "INF", "OPT", 0 } }, { 204, { "NEW", "SAV", "LOD", 0 } } };
		for (i = 0; i < 5; i++) for (j = 0; j < 4; j++) if (m[i].t[j]) for (x = 0; x < 2; x++) {
			button(d, m[i].x + 23 * x, 111 + 19 * j, 22, 18, x); str(d, m[i].x + 23 * x + 2, 117 + 19 * j, m[i].t[j], x ? AMBER : INK);
		} }
	for (i = 0; i < 5; i++) img_fill(d, 48 + 50 * i + (i == 1 ? 2 : 0), 111, 3, i == 1 ? 72 : 54, LIGHT);
	/* colours */
	k->vis[0] = LCD; k->vis[1] = RGB_(30, 34, 42);
	for (i = 0; i < 16; i++) k->vis[2 + i] = heat(15 - i, 16);
	for (i = 0; i < 5; i++) k->vis[18 + i] = RGB_(255 - 30 * i, 176 - 20 * i, 48);
	k->vis[23] = INK;
	k->pl_normal = RGB_(170, 180, 200); k->pl_current = AMBER; k->pl_bg = LCD; k->pl_selbg = RGB_(48, 60, 96);
}
