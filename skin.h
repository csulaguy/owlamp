/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* skin.h - classic (Winamp 2.x) skins: bitmaps and colour files, from a directory or a .wsz/.zip */
#ifndef SKIN_H
#define SKIN_H

/* 24-bit B,G,R rows, bottom row first and padded to 4 bytes: what a 24-bit DIB wants */
typedef struct { int w, h, stride; unsigned char *px; } Img;
#define PIX(im, x, y) ((im)->px + (long)((im)->h - 1 - (y)) * (im)->stride + (x) * 3)

enum { S_MAIN, S_TITLEBAR, S_CBUTTONS, S_SHUFREP, S_MONOSTER, S_PLAYPAUS, S_NUMBERS, S_NUMS_EX, S_POSBAR,
       S_VOLUME, S_BALANCE, S_TEXT, S_EQMAIN, S_EQ_EX, S_PLEDIT, S_COUNT };

typedef unsigned long Rgb;		/* 0xRRGGBB */
#define RGB_(r, g, b) ((Rgb)(r) << 16 | (Rgb)(g) << 8 | (Rgb)(b))

struct skin {
	Img s[S_COUNT];
	Rgb vis[24];
	Rgb pl_normal, pl_current, pl_bg, pl_selbg;
	char name[128];
};
extern struct skin skin;

int  img_new(Img *im, int w, int h);
void img_free(Img *im);
void img_fill(Img *im, int x, int y, int w, int h, Rgb c);
void img_blit(Img *d, int x, int y, const Img *s, int sx, int sy, int w, int h);
int  bmp_decode(const unsigned char *b, long n, Img *out);	/* 1/4/8/16/24/32 bit, RLE4/8, OS/2 or Windows header */

void skin_init(void);				/* loads the built-in skin */
int  skin_load(const char *path);		/* "" = built-in. On failure the old skin stays; -1 */
void defskin_draw(struct skin *k);		/* defskin.c */
#endif
