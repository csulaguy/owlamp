/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* mmpm.c - sound through MMPM/2, so through whatever card OS/2 has a driver for.

   The wave audio device plays a playlist that lives in memory: NBUF buffers in a ring, a message after
   each one, and a jump back to the top. A message means MMPM/2 has taken the buffer, not that it has been
   heard: it reads ahead, about nine of our buffers with an SB16. So the buffers behind it are left alone
   for as long as possible, and only the MARGIN next ones are kept filled.
   Every MMPM/2 since OS/2 2.1 can do this; the direct interface (DART) came later and is not needed.

   MDM.DLL is loaded by hand, so that the program also starts where multimedia is not installed.
   The messages go to a window with a thread of its own. The commands must come from another thread:
   MCI_STOP waits for the streams, and the streams can be waiting for the window to take a message. */
#define INCL_DOS
#define INCL_WIN
#include <os2.h>
#define INCL_MCIOS2
#include <os2me.h>
#include <process.h>
#include <string.h>
#include "mmpm.h"


typedef struct { ULONG op, a, b, c; } PLAYLINE;

static ULONG (APIENTRY *send)(USHORT, USHORT, ULONG, PVOID, USHORT);
static HMODULE mdm;
static HAB hab;
static HMQ hmq;
static volatile HWND hwnd;
static HEV up, done;
static PLAYLINE *list;
static char *mem;
static USHORT id;
static volatile int isopen, active;
static mm_fill_fn fill;
static mm_heard_fn heard;
static unsigned long filled;		/* buffers filled since the start */
static ULONG started;
static int ahead = 9, lost;
unsigned long mm_msgs;
unsigned long mm_error;

static void put(void) { int i = (int)(filled % NBUF); fill((short *)(mem + i * BUFBYTES), i); filled++; }

static MRESULT EXPENTRY mmproc(HWND h, ULONG m, MPARAM a, MPARAM b)
{
	switch (m) {
	case MM_MCIPLAYLISTMESSAGE: {
		int k = (int)LONGFROMMP(b);
		if (!isopen || k < 0 || k >= NBUF) return 0;
		mm_msgs++;
		if (mm_msgs == 2 * NBUF && !lost) {	/* it runs steadily now: how far ahead is it? */
			ULONG t;
			int d;
			DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &t, sizeof t);
			d = (int)mm_msgs - (int)((t - started) * 441 / (BUFFRAMES * 10L));
			ahead = d < 1 ? 1 : d > NBUF - MARGIN - 1 ? NBUF - MARGIN - 1 : d;
		}
		while (filled < mm_msgs + MARGIN) put();
		heard((k + 1 + NBUF - ahead) % NBUF);
		return 0; }
	case MM_MCINOTIFY: if (SHORT2FROMMP(b) == MCI_PLAY && SHORT1FROMMP(b) != MCI_NOTIFY_SUPERSEDED) DosPostEventSem(done); return 0;
	case MM_MCIPASSDEVICE: active = SHORT1FROMMP(b) == MCI_GAINING_USE; if (!active) lost = 1; return 0;
	}
	return WinDefWindowProc(h, m, a, b);
}

static void msgthread(void *x)
{
	QMSG q;
	(void)x;
	DosSetPriority(PRTYS_THREAD, PRTYC_TIMECRITICAL, 0, 0);
	hab = WinInitialize(0);
	if ((hmq = WinCreateMsgQueue(hab, 100)) != 0) {
		WinCancelShutdown(hmq, TRUE);
		WinRegisterClass(hab, "OwlAmpSound", mmproc, 0, 0);
		hwnd = WinCreateWindow(HWND_OBJECT, "OwlAmpSound", "", 0, 0, 0, 0, 0, HWND_OBJECT, HWND_BOTTOM, 1, 0, 0);
	}
	DosPostEventSem(up);
	if (hwnd) {
		while (WinGetMsg(hab, &q, 0, 0, 0)) WinDispatchMsg(hab, &q);
		WinDestroyWindow(hwnd);
	}
	hwnd = 0;
	if (hmq) WinDestroyMsgQueue(hmq);
	WinTerminate(hab);
	DosPostEventSem(up);
}

int mm_init(mm_fill_fn f, mm_heard_fn h)	/* 0 = MMPM/2 is there */
{
	char bad[64];
	ULONG c;
	fill = f; heard = h;
	if (DosLoadModule(bad, sizeof bad, "MDM", &mdm)) return -1;
	if (DosQueryProcAddr(mdm, 0, "mciSendCommand", (PFN *)&send) && DosQueryProcAddr(mdm, 1, 0, (PFN *)&send)) return -1;
	/* one block; tiled, because some sound drivers are 16-bit */
	if (DosAllocMem((PPVOID)&mem, NBUF * BUFBYTES + 4096, PAG_COMMIT | PAG_READ | PAG_WRITE | OBJ_TILE)) return -1;
	list = (PLAYLINE *)(mem + NBUF * BUFBYTES);
	if (DosCreateEventSem(0, &done, 0, 0)) return -1;
	if (DosCreateEventSem(0, &up, 0, 0) || _beginthread(msgthread, 0, 32768, 0) == -1) return -1;
	DosWaitEventSem(up, SEM_INDEFINITE_WAIT); DosResetEventSem(up, &c);
	return hwnd ? 0 : -1;
}

int mm_open(void)	/* open the device and start it; 0 = it plays */
{
	MCI_OPEN_PARMS o;
	MCI_WAVE_SET_PARMS s;
	MCI_PLAY_PARMS p;
	MCI_GENERIC_PARMS g;
	int i;
	ULONG c;
	if (isopen) return 0;
	if (!send || !mem) return -1;
	memset(&o, 0, sizeof o); memset(&s, 0, sizeof s); memset(&p, 0, sizeof p); memset(&g, 0, sizeof g);
	o.hwndCallback = s.hwndCallback = p.hwndCallback = g.hwndCallback = hwnd;
	o.pszDeviceType = "waveaudio"; o.pszElementName = (PSZ)list;
	if ((mm_error = send(0, MCI_OPEN, MCI_WAIT | MCI_OPEN_PLAYLIST | MCI_OPEN_SHAREABLE, &o, 0) & 0xffff) != 0) return -1;
	id = o.usDeviceID;
	s.usChannels = 2; s.ulSamplesPerSec = 44100; s.usBitsPerSample = 16;
	/* one at a time: the oldest drivers refuse them together */
	mm_error = send(id, MCI_SET, MCI_WAIT | MCI_WAVE_SET_BITSPERSAMPLE, &s, 0) & 0xffff;
	if (!mm_error) mm_error = send(id, MCI_SET, MCI_WAIT | MCI_WAVE_SET_CHANNELS, &s, 0) & 0xffff;
	if (!mm_error) mm_error = send(id, MCI_SET, MCI_WAIT | MCI_WAVE_SET_SAMPLESPERSEC, &s, 0) & 0xffff;
	if (!mm_error) mm_error = send(id, MCI_ACQUIREDEVICE, MCI_WAIT | MCI_ACQUIRE_QUEUE, &g, 0) & 0xffff;
	if (!mm_error) {
		for (i = 0; i < NBUF; i++) {
			list[2 * i].op = DATA_OPERATION; list[2 * i].a = (ULONG)(mem + i * BUFBYTES); list[2 * i].b = BUFBYTES;
			list[2 * i + 1].op = MESSAGE_OPERATION; list[2 * i + 1].b = i;
		}
		list[2 * NBUF].op = BRANCH_OPERATION; list[2 * NBUF].b = 0;
		DosResetEventSem(done, &c);
		memset(mem, 0, NBUF * BUFBYTES);
		for (filled = 0; filled < STARTBUFS; ) put();
		isopen = active = 1; mm_msgs = 0; lost = 0;
		DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &started, sizeof started);
		mm_error = send(id, MCI_PLAY, MCI_NOTIFY, &p, 0) & 0xffff;
	}
	if (mm_error) { isopen = 0; send(id, MCI_CLOSE, MCI_WAIT, &g, 0); return -1; }
	return 0;
}

/* Silence what MMPM/2 has not taken yet; returns the first such buffer. What it has taken will still be heard:
   some drivers have copied it already. */
int mm_hush(void)
{
	unsigned long i;
	int first = (int)(mm_msgs % NBUF);
	if (!isopen) return -1;
	for (i = mm_msgs; i < filled; i++) memset(mem + (i % NBUF) * BUFBYTES, 0, BUFBYTES);
	return first;
}

/* Let the playlist run out instead of using MCI_STOP: a stream that ends by itself is the well-trodden path
   in every driver. (IBM's SB16 driver locks up QEMU's card when stopped halfway, and the OwlWave driver only
   goes quiet at the end of a stream.) What is still queued is silence by then, so it stops at once anyway. */
void mm_close(void)
{
	MCI_GENERIC_PARMS g;
	int i;
	if (!isopen) return;
	mm_hush();
	isopen = 0;
	for (i = 0; i < NBUF; i++) list[2 * i + 1].op = EXIT_OPERATION;
	g.hwndCallback = hwnd;
	if (!active || DosWaitEventSem(done, 2000)) send(id, MCI_STOP, MCI_WAIT, &g, 0);
	send(id, MCI_CLOSE, MCI_WAIT, &g, 0);
}

int mm_isopen(void) { return isopen; }
int mm_active(void) { return active; }

void mm_exit(void)
{
	mm_close();
	if (hwnd) { WinPostMsg(hwnd, WM_QUIT, 0, 0); DosWaitEventSem(up, 2000); }
	if (mdm) DosFreeModule(mdm);
}
