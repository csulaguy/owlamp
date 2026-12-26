/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
#ifndef MMPM_H
#define MMPM_H
#define NBUF 32			/* buffers in the ring */
#define STARTBUFS 16		/* filled before the start; MMPM/2 grabs a dozen at once */
#define MARGIN 4		/* kept filled in front of MMPM/2; about 90 ms */
#define BUFFRAMES 1024
#define BUFBYTES (BUFFRAMES * 4)
typedef void (*mm_fill_fn)(short *buf, int which);	/* fill one buffer: BUFFRAMES stereo frames */
typedef void (*mm_heard_fn)(int which);			/* this buffer is being heard about now */
int  mm_init(mm_fill_fn f, mm_heard_fn h);		/* both are called on a thread of their own */
int  mm_open(void);
void mm_close(void);		/* takes a few buffers' time */
int  mm_hush(void);
int  mm_isopen(void);
int  mm_active(void);		/* 0 while another program has the device */
void mm_exit(void);
extern unsigned long mm_msgs, mm_error;
#endif
