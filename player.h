/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
#ifndef PLAYER_H
#define PLAYER_H
int  player_init(void);
void player_exit(void);
int  player_has_device(void);		/* valid once something has been played */
extern void (*player_ended)(void);	/* called on the output thread when a song has been heard */
#endif
