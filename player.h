/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
#ifndef PLAYER_H
#define PLAYER_H
int  player_init(void);
void player_exit(void);
const char *player_output(void);		/* where the sound goes right now, 0 = nowhere */
extern int player_direct;		/* set before player_init: skip MMPM/2, use the OwlWave driver */
extern void (*player_nosound)(void);	/* called on the output thread when there is nothing to play on */
extern void (*player_ended)(void);	/* called on the output thread when a song has been heard */
#endif
