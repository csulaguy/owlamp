/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* ui.h - OwlAmp's three windows, independent of the system: draws into images, takes mouse and key
   events, and calls the plat_ functions, which os2main.c (or the Linux test, uitest.c) provides. */
#ifndef UI_H
#define UI_H
#define VERSION "0.2"
#include "skin.h"

enum { W_MAIN, W_EQ, W_PL, W_COUNT };
struct win {
	int x, y, w, h;			/* on the screen, y downwards, unscaled size */
	int open, shade, active;
	Img im;
	int dx0, dy0, dx1, dy1;		/* what changed since the last plat_paint */
};
extern struct win win[W_COUNT];

enum { ST_STOP, ST_PLAY, ST_PAUSE };
struct settings {
	int vol, bal;			/* 0..100, -100..100 */
	int shuffle, repeat, remain, dbl, vismode;
	int eq_on, eq_auto, eq[11];	/* preamp, then 10 bands: -120..120 = tenths of a dB */
	char skin[300];
};
extern struct settings set;

struct track { char *path, *title; long ms; int sel, probed; };	/* ms -1: unknown */
extern struct track *pl;
extern int pl_n, pl_cur;

/* 1-bit glyphs for the playlist: rows[c][y], bit 15 = left */
struct font { int h; unsigned char w[256]; unsigned short rows[256][24]; };
extern struct font uifont;

enum { M_DOWN, M_UP, M_MOVE, M_DBL, M_RDOWN };
enum { MOD_SHIFT = 1, MOD_CTRL = 2, MOD_ALT = 4 };
enum { KEY_UP = 1000, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_PGUP, KEY_PGDN, KEY_HOME, KEY_END, KEY_DEL, KEY_ENTER, KEY_F1, KEY_PAD0 /* .. KEY_PAD0 + 9 */ };

void ui_init(void);
void ui_skin(const char *path);			/* load, then redraw everything */
void ui_redraw(void);
void ui_mouse(int w, int what, int x, int y, int sx, int sy, int mods);	/* x,y in the window, sx,sy on the screen */
int  ui_key(int k, int mods);			/* 0 = not one of ours */
void ui_active(int w, int on);
void ui_tick(void);				/* about 20 times a second */
void ui_open(int w, int open);
void ui_track_ended(void);
void ui_message(const char *s);			/* a few seconds in the title display */

void pl_add(const char *path);			/* a song or an .m3u/.pls list */
void pl_clear(void);
void pl_play(int i);
int  pl_save(const char *path);

/* the player */
int  play_open(const char *path);		/* start playing; 0 = ok */
void play_pause(int on);
void play_stop(void);
void play_seek(long ms);
void play_volume(int vol, int bal);
void play_eq(int on, const int *db10);		/* 11 values */
int  play_state(void);
long play_pos(void);				/* ms heard */
long play_len(void);
void play_format(int *kbps, int *khz, int *ch);
int  play_wave(short *mono, int n);		/* the last n samples heard; 0 = nothing playing */

/* the system */
enum { ASK_FILES, ASK_DIR, ASK_URL, ASK_LOADLIST, ASK_SAVELIST, ASK_MENU, ASK_SKIN, ASK_INFO, ASK_PRESETS, ASK_JUMP, ASK_JUMPTIME, ASK_ABOUT };
void plat_ask(int what, int w, int x, int y);	/* a dialog or a menu at x,y in window w */
void plat_layout(int w);			/* win[w]'s position, size or openness changed */
void plat_paint(int w);				/* copy win[w]'s changed part to the screen */
void plat_minimize(void);
void plat_quit(void);
void plat_screen(int *w, int *h);
unsigned long plat_ms(void);
int  plat_probe(const char *path, long *ms, char *title, int len);
#endif
