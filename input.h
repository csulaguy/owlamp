/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* input.h - decoders: MP3/MP2 (minimp3) and PCM WAV, always giving 16-bit stereo */
#ifndef INPUT_H
#define INPUT_H
struct ininfo { long rate; int ch, kbps; long ms; int vbr; };	/* ms: length, -1 unknown */
int  in_open(const char *path);					/* 0 = ok */
int  in_read(short *pcm, int frames);				/* frames given; 0 = end of the song */
void in_seek(long ms);
void in_close(void);
extern struct ininfo in_info;

/* length and title without disturbing the song being decoded. title may stay empty. */
int  in_probe(const char *path, long *ms, char *title, int tlen);
#endif
