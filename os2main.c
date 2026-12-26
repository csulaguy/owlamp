/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* os2main.c - OwlAmp's Presentation Manager side: windows, painting, menus, dialogs, settings.
       owlamp [songs, lists, or a .wsz skin...] */
#define INCL_WIN
#define INCL_GPI
#define INCL_DOS
#define INCL_DEV
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include "ui.h"
#include "input.h"
#include "player.h"
#include "owlamp.h"

#define WM_ENDED (WM_USER + 1)
#define WM_NOSOUND (WM_USER + 2)
#define TICK 1
static HAB hab;
static HWND frame[W_COUNT], client[W_COUNT];
static char home[260], lastdir[260];
static int scrw, scrh, colors, ready;

unsigned long plat_ms(void) { ULONG t; DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &t, sizeof t); return t; }
void plat_screen(int *w, int *h) { *w = scrw; *h = scrh; }

/* ------------------------------------------------------------------ painting */
static unsigned char near_[4096];	/* 4-bit R,G,B -> the display's own colour */
static LONG real[256];
static int amp;				/* how far apart its colours are: the dither's strength */
static unsigned char *idx[W_COUNT];	/* the window in display colours, up to 256 of them */
static long idxsize[W_COUNT];

static void find_colors(HPS hps)
{
	HDC hdc = GpiQueryDevice(hps);
	LONG planes = 1, bits = 1;
	int i, j, n;
	DevQueryCaps(hdc, CAPS_COLOR_PLANES, 1, &planes);
	DevQueryCaps(hdc, CAPS_COLOR_BITCOUNT, 1, &bits);
	colors = planes * bits >= 8 ? (planes * bits == 8 ? 256 : 0) : 1 << (planes * bits);	/* 0: true colour */
	if (!colors) return;
	n = (int)GpiQueryRealColors(hps, 0, 0, colors, real);
	if (n < 2) { static const LONG v[16] = { 0, 0x80, 0x8000, 0x8080, 0x800000, 0x800080, 0x808000, 0x808080, 0xcccccc, 0xff, 0xff00, 0xffff, 0xff0000, 0xff00ff, 0xffff00, 0xffffff };
		for (n = 0; n < 16; n++) real[n] = v[n]; }
	amp = n > 16 ? 28 : 72;
	for (i = 0; i < 4096; i++) {
		int r = (i >> 8) * 17, g = (i >> 4 & 15) * 17, b = (i & 15) * 17;
		long best = 0x7fffffff;
		for (j = 0; j < n; j++) {
			int dr = r - (int)(real[j] >> 16 & 255), dg = g - (int)(real[j] >> 8 & 255), db = b - (int)(real[j] & 255);
			long d = 3L * dr * dr + 6L * dg * dg + (long)db * db;
			if (d < best) { best = d; near_[i] = (unsigned char)j; }
		}
	}
}

static void blit(HPS hps, int w, int x0, int y0, int x1, int y1)	/* window coordinates, y down, end exclusive */
{
	static struct { BITMAPINFOHEADER2 h; RGB2 pal[256]; } bi;
	Img *im = &win[w].im;
	POINTL p[4];
	int k = set.dbl ? 2 : 1;
	PVOID bits = im->px;
	if (!im->px || x1 <= x0 || y1 <= y0) return;
	memset(&bi.h, 0, sizeof bi.h);
	bi.h.cbFix = sizeof bi.h; bi.h.cx = im->w; bi.h.cy = im->h; bi.h.cPlanes = 1; bi.h.cBitCount = 24;
	if (colors) {
		static const signed char bay[4][4] = { { -8, 0, -6, 2 }, { 4, -4, 6, -2 }, { -5, 3, -7, 1 }, { 7, -1, 5, -3 } };
		int st = (im->w + 3) & ~3, x, y, i;
		if (idxsize[w] < (long)st * im->h) { free(idx[w]); idxsize[w] = (long)st * im->h; if (!(idx[w] = malloc(idxsize[w]))) { idxsize[w] = 0; return; } }
		for (y = y0; y < y1; y++) {
			const unsigned char *s = PIX(im, x0, y);
			unsigned char *d = idx[w] + (long)(im->h - 1 - y) * st + x0;
			for (x = x0; x < x1; x++, s += 3) {
				int t = bay[y & 3][x & 3] * amp / 16 + 8, b = s[0] + t, g = s[1] + t, r = s[2] + t;
				r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
				*d++ = near_[(r & 0xf0) << 4 | (g & 0xf0) | b >> 4];
			}
		}
		for (i = 0; i < 256; i++) { bi.pal[i].bBlue = (BYTE)real[i]; bi.pal[i].bGreen = (BYTE)(real[i] >> 8); bi.pal[i].bRed = (BYTE)(real[i] >> 16); bi.pal[i].fcOptions = 0; }
		bi.h.cBitCount = 8; bits = idx[w];
	}
	p[2].x = x0; p[2].y = im->h - y1; p[3].x = x1; p[3].y = im->h - y0;
	p[0].x = x0 * k; p[0].y = (im->h - y1) * k; p[1].x = x1 * k - 1; p[1].y = (im->h - y0) * k - 1;
	GpiDrawBits(hps, bits, (PBITMAPINFO2)&bi, 4, p, ROP_SRCCOPY, BBO_IGNORE);
}

void plat_paint(int w)
{
	HPS hps;
	if (!ready || !client[w]) return;
	hps = WinGetPS(client[w]);
	blit(hps, w, win[w].dx0, win[w].dy0, win[w].dx1, win[w].dy1);
	WinReleasePS(hps);
}

void plat_layout(int w)
{
	int k = set.dbl ? 2 : 1;
	if (!frame[w]) return;
	WinSetWindowPos(frame[w], 0, win[w].x, scrh - win[w].y - win[w].h * k, win[w].w * k, win[w].h * k,
		SWP_MOVE | SWP_SIZE | (win[w].open ? SWP_SHOW : SWP_HIDE));
}

/* the playlist's letters, taken from a system font */
static void load_font(void)
{
	HPS wps = WinGetPS(client[W_MAIN]), mps;
	HDC mdc;
	SIZEL sz;
	FONTMETRICS fm;
	FATTRS fa;
	HBITMAP bm;
	BITMAPINFOHEADER2 bh;
	static struct { BITMAPINFOHEADER2 h; RGB2 pal[2]; } bi;
	static ULONG bits[24];
	int c, y;
	GpiQueryFontMetrics(wps, sizeof fm, &fm);
	WinReleasePS(wps);
	sz.cx = sz.cy = 0;
	mdc = DevOpenDC(hab, OD_MEMORY, "*", 0, 0, NULLHANDLE);
	mps = GpiCreatePS(hab, mdc, &sz, PU_PELS | GPIT_MICRO | GPIA_ASSOC);
	memset(&bh, 0, sizeof bh); bh.cbFix = 16; bh.cx = 32; bh.cy = 24; bh.cPlanes = 1; bh.cBitCount = 1;
	bm = GpiCreateBitmap(mps, &bh, 0, 0, 0);
	GpiSetBitmap(mps, bm);
	memset(&fa, 0, sizeof fa);
	fa.usRecordLength = sizeof fa; fa.lMatch = fm.lMatch; strcpy(fa.szFacename, fm.szFacename);
	fa.lMaxBaselineExt = fm.lMaxBaselineExt; fa.lAveCharWidth = fm.lAveCharWidth; fa.usCodePage = fm.usCodePage;
	GpiCreateLogFont(mps, 0, 1, &fa); GpiSetCharSet(mps, 1);
	uifont.h = (int)(fm.lMaxBaselineExt > 24 ? 24 : fm.lMaxBaselineExt);
	for (c = 32; c < 256; c++) {
		POINTL p, box[TXTBOX_COUNT];
		CHAR s = (CHAR)c;
		RECTL r;
		r.xLeft = r.yBottom = 0; r.xRight = 32; r.yTop = 24;
		GpiErase(mps); WinFillRect(mps, &r, CLR_FALSE);
		GpiSetColor(mps, CLR_TRUE); GpiSetBackMix(mps, BM_LEAVEALONE);
		p.x = 0; p.y = fm.lMaxDescender;
		GpiCharStringAt(mps, &p, 1, &s);
		GpiQueryTextBox(mps, 1, &s, TXTBOX_COUNT, box);
		uifont.w[c] = (unsigned char)(box[TXTBOX_CONCAT].x > 16 ? 16 : box[TXTBOX_CONCAT].x);
		memset(&bi, 0, sizeof bi); bi.h.cbFix = sizeof bi.h; bi.h.cx = 32; bi.h.cy = 24; bi.h.cPlanes = 1; bi.h.cBitCount = 1;
		if (GpiQueryBitmapBits(mps, 0, 24, (PBYTE)bits, (PBITMAPINFO2)&bi) <= 0) continue;
		for (y = 0; y < uifont.h; y++) {
			const unsigned char *b = (const unsigned char *)&bits[uifont.h - 1 - y];
			unsigned v = b[0] << 8 | b[1];
			/* which of the two colours is the text depends on the device */
			if (bi.pal[1].bRed + bi.pal[1].bGreen + bi.pal[1].bBlue < bi.pal[0].bRed + bi.pal[0].bGreen + bi.pal[0].bBlue) v = ~v & 0xffff;
			uifont.rows[c][y] = (unsigned short)v;
		}
	}
	/* CLR_TRUE may be either value: a space must come out empty */
	if (uifont.rows[' '][0] & 0x8000) for (c = 0; c < 256; c++) for (y = 0; y < uifont.h; y++) uifont.rows[c][y] = (unsigned short)~uifont.rows[c][y];
	GpiSetBitmap(mps, NULLHANDLE); GpiDeleteBitmap(bm); GpiDestroyPS(mps); DevCloseDC(mdc);
}

/* ------------------------------------------------------------------ songs */
int plat_probe(const char *path, long *ms, char *title, int len)
{
	static const unsigned char to850[64] = {	/* ISO 8859-1 C0..FF, as tags have it */
		0xb7,0xb5,0xb6,0xc7,0x8e,0x8f,0x92,0x80,0xd4,0x90,0xd2,0xd3,0xde,0xd6,0xd7,0xd8, 0xd1,0xa5,0xe3,0xe0,0xe2,0xe5,0x99,0x9e,0x9d,0xeb,0xe9,0xea,0x9a,0xed,0xe8,0xe1,
		0x85,0xa0,0x83,0xc6,0x84,0x86,0x91,0x87,0x8a,0x82,0x88,0x89,0x8d,0xa1,0x8c,0x8b, 0xd0,0xa4,0x95,0xa2,0x93,0xe4,0x94,0xf6,0x9b,0x97,0xa3,0x96,0x81,0xec,0xe7,0x98 };
	int rc = in_probe(path, ms, title, len);
	unsigned char *p;
	if (!rc) for (p = (unsigned char *)title; *p; p++) if (*p >= 0xc0) *p = to850[*p - 0xc0]; else if (*p >= 0x80 || *p < 32) *p = ' ';
	return rc;
}

static int ext_is(const char *p, const char *list)	/* ".mp3.wav" style */
{
	const char *d = strrchr(p, '.');
	char e[8];
	int i;
	if (!d || strlen(d) > 4) return 0;
	for (i = 0; d[i]; i++) e[i] = (char)tolower((unsigned char)d[i]);
	e[i] = 0;
	return i > 1 && strstr(list, e) != 0;
}
#define SONGS ".mp3.mp2.wav"

static void add_dir(const char *dir, int deep)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char p[600];
	int n = (int)strlen(dir);
	const char *sep = n && dir[n - 1] == '\\' ? "" : "\\";
	if (!d) return;
	while ((e = readdir(d)) != 0) {
		if (e->d_name[0] == '.' && (!e->d_name[1] || e->d_name[1] == '.')) continue;
		if (n + strlen(e->d_name) > 500) continue;
		sprintf(p, "%s%s%s", dir, sep, e->d_name);
		if (e->d_attr & _A_SUBDIR) { if (deep < 8) add_dir(p, deep + 1); }
		else if (ext_is(p, SONGS)) pl_add(p);
	}
	closedir(d);
}

/* a file from the command line, a dialog or a drop */
static void take(const char *path)
{
	FILESTATUS3 st;
	if (ext_is(path, ".wsz")) { ui_skin(path); return; }
	if (!DosQueryPathInfo((PSZ)path, FIL_STANDARD, &st, sizeof st) && (st.attrFile & FILE_DIRECTORY)) add_dir(path, 0);
	else pl_add(path);
}

/* ------------------------------------------------------------------ dialogs and menus */
static int file_dialog(int w, const char *title, const char *mask, int save, int multi, void (*fn)(const char *))
{
	static FILEDLG fd;
	int i, ok;
	memset(&fd, 0, sizeof fd);
	fd.cbSize = sizeof fd;
	fd.fl = FDS_CENTER | (save ? FDS_SAVEAS_DIALOG | FDS_ENABLEFILELB : FDS_OPEN_DIALOG) | (multi ? FDS_MULTIPLESEL : 0);
	fd.pszTitle = (PSZ)title;
	sprintf(fd.szFullFile, "%.200s%s%s", lastdir, lastdir[0] && lastdir[strlen(lastdir) - 1] != '\\' ? "\\" : "", mask);
	ok = WinFileDlg(HWND_DESKTOP, frame[w], &fd) && fd.lReturn == DID_OK;
	if (ok) {
		char *s;
		if (multi && fd.papszFQFilename) { for (i = 0; i < (int)fd.ulFQFCount; i++) fn((*fd.papszFQFilename)[i]); }
		else fn(fd.szFullFile);
		strcpy(lastdir, multi && fd.papszFQFilename ? (*fd.papszFQFilename)[0] : fd.szFullFile);
		if ((s = strrchr(lastdir, '\\')) != 0) s[s == lastdir + 2] = 0;
	}
	if (fd.papszFQFilename) WinFreeFileDlgList(fd.papszFQFilename);
	return ok;
}
static void fn_dir(const char *p) { char d[300]; char *s; strcpy(d, p); if ((s = strrchr(d, '\\')) != 0) s[s == d + 2] = 0; add_dir(d, 0); }
static void fn_save(const char *p) { char b[300]; strcpy(b, p); if (!strchr(b + (strrchr(b, '\\') ? strrchr(b, '\\') - b : 0), '.')) strcat(b, ".m3u"); ui_message(pl_save(b) ? "Can't save the list" : "List saved"); }

enum { ID_FILES = 100, ID_DIR, ID_LOAD, ID_SAVE, ID_EQ, ID_PL, ID_DBL, ID_REMAIN, ID_SHUF, ID_REP, ID_INFO, ID_ABOUT, ID_EXIT, ID_SKINSUB, ID_JUMP, ID_TIME,
       ID_PRESET = 200, ID_SKIN0 = 300 };
static char *skins[400];
static int nskins;

static int cmpstr(const void *a, const void *b) { return stricmp(*(char **)a, *(char **)b); }
static void find_skins(void)
{
	DIR *d;
	struct dirent *e;
	char dir[300], p[600];
	while (nskins) free(skins[--nskins]);
	sprintf(dir, "%s\\SKINS", home);
	if (!(d = opendir(dir))) return;
	while ((e = readdir(d)) != 0 && nskins < 400) {
		if (e->d_name[0] == '.') continue;
		if (!(e->d_attr & _A_SUBDIR) && !ext_is(e->d_name, ".wsz.zip")) continue;
		sprintf(p, "%s\\%.255s", dir, e->d_name);
		skins[nskins++] = strdup(p);
	}
	closedir(d);
	qsort(skins, nskins, sizeof *skins, cmpstr);
}

static void item(HWND m, int id, const char *t, int check, HWND sub)
{
	MENUITEM mi;
	memset(&mi, 0, sizeof mi);
	mi.iPosition = MIT_END; mi.id = (USHORT)id; mi.hwndSubMenu = sub;
	mi.afStyle = (USHORT)(!t ? MIS_SEPARATOR : sub ? MIS_TEXT | MIS_SUBMENU : MIS_TEXT);
	mi.afAttribute = (USHORT)(check ? MIA_CHECKED : 0);
	WinSendMsg(m, MM_INSERTITEM, MPFROMP(&mi), MPFROMP(t ? t : ""));
}

static const struct { const char *n; signed char v[11]; } preset[] = {	/* dB: preamp, then the bands */
	{ "Flat", { 0,0,0,0,0,0,0,0,0,0,0 } }, { "Rock", { -4,6,4,-2,-4,-1,3,6,7,7,7 } }, { "Pop", { -3,-1,3,5,5,3,0,-1,-1,-1,-1 } },
	{ "Classical", { 0,0,0,0,0,0,0,-4,-4,-4,-6 } }, { "Dance", { -4,6,5,2,0,0,-3,-4,-4,0,0 } }, { "Bass", { -5,7,7,6,3,1,-2,-4,-5,-6,-6 } },
	{ "Treble", { -5,-6,-6,-5,-2,1,5,7,7,7,7 } }, { "Small speakers", { -4,4,6,4,1,0,2,3,4,4,3 } }, { "Vocal", { -3,-3,-2,0,3,5,5,3,1,0,-1 } } };

/* does the song's title or file name hold these letters? */
static int holds(int i, const char *want)
{
	const char *s[2];
	int k, j, n = (int)strlen(want);
	s[0] = pl[i].title; s[1] = pl[i].path;
	for (k = 0; k < 2; k++) for (; s[k] && *s[k]; s[k]++) {
		for (j = 0; j < n && s[k][j] && tolower((unsigned char)s[k][j]) == tolower((unsigned char)want[j]); j++) ;
		if (j == n) return 1;
	}
	return n == 0;
}

static MRESULT EXPENTRY jumpproc(HWND h, ULONG m, MPARAM a, MPARAM b)
{
	HWND l = WinWindowFromID(h, DC_LIST);
	char t[400];
	int i, at;
	switch (m) {
	case WM_INITDLG:
		WinSendDlgItemMsg(h, DC_TEXT, EM_SETTEXTLIMIT, MPFROMSHORT(100), 0);
		WinPostMsg(h, WM_USER, 0, 0);
		break;
	case WM_USER: {		/* fill the list with the songs that match */
		char w[104];
		WinQueryDlgItemText(h, DC_TEXT, sizeof w, (PSZ)w);
		WinEnableWindowUpdate(l, FALSE);
		WinSendMsg(l, LM_DELETEALL, 0, 0);
		for (i = 0; i < pl_n; i++) if (holds(i, w)) {
			const char *s = pl[i].title && pl[i].title[0] ? pl[i].title : strrchr(pl[i].path, '\\') ? strrchr(pl[i].path, '\\') + 1 : pl[i].path;
			sprintf(t, "%d. %.300s", i + 1, s);
			at = (int)WinSendMsg(l, LM_INSERTITEM, MPFROMSHORT(LIT_END), MPFROMP(t));
			WinSendMsg(l, LM_SETITEMHANDLE, MPFROMSHORT(at), MPFROMLONG(i));
		}
		WinSendMsg(l, LM_SELECTITEM, MPFROMSHORT(0), MPFROMSHORT(TRUE));
		WinShowWindow(l, TRUE);
		return 0; }
	case WM_CONTROL:
		if (SHORT1FROMMP(a) == DC_TEXT && SHORT2FROMMP(a) == EN_CHANGE) WinPostMsg(h, WM_USER, 0, 0);
		if (SHORT1FROMMP(a) == DC_LIST && SHORT2FROMMP(a) == LN_ENTER) WinPostMsg(h, WM_COMMAND, MPFROMSHORT(DID_OK), 0);
		return 0;
	case WM_CHAR:		/* up and down move in the list while typing */
		if (!(SHORT1FROMMP(a) & KC_KEYUP) && (SHORT1FROMMP(a) & KC_VIRTUALKEY) && (SHORT2FROMMP(b) == VK_UP || SHORT2FROMMP(b) == VK_DOWN)) {
			at = SHORT1FROMMR(WinSendMsg(l, LM_QUERYSELECTION, MPFROMSHORT(LIT_FIRST), 0));
			at = at == LIT_NONE ? 0 : at + (SHORT2FROMMP(b) == VK_UP ? -1 : 1);
			if (at >= 0) WinSendMsg(l, LM_SELECTITEM, MPFROMSHORT(at), MPFROMSHORT(TRUE));
			return MRFROMLONG(TRUE);
		}
		break;
	case WM_COMMAND:
		i = -1;
		if (SHORT1FROMMP(a) == DID_OK) {
			at = SHORT1FROMMR(WinSendMsg(l, LM_QUERYSELECTION, MPFROMSHORT(LIT_FIRST), 0));
			if (at == LIT_NONE) return 0;
			i = (int)WinSendMsg(l, LM_QUERYITEMHANDLE, MPFROMSHORT(at), 0);
		}
		WinDismissDlg(h, i + 1);
		return 0;
	}
	return WinDefDlgProc(h, m, a, b);
}

static MRESULT EXPENTRY timeproc(HWND h, ULONG m, MPARAM a, MPARAM b)
{
	char t[40];
	if (m == WM_INITDLG) {
		long p = play_pos() / 1000;
		sprintf(t, "%ld:%02ld", p / 60, p % 60);
		WinSetDlgItemText(h, DC_TEXT, (PSZ)t);
		WinSendDlgItemMsg(h, DC_TEXT, EM_SETSEL, MPFROM2SHORT(0, 40), 0);
	} else if (m == WM_COMMAND) {
		int mi = 0, s = 0, n = 0;
		if (SHORT1FROMMP(a) == DID_OK) {
			WinQueryDlgItemText(h, DC_TEXT, sizeof t, (PSZ)t);
			n = sscanf(t, "%d:%d", &mi, &s);
			if (n == 1) { s = mi; mi = 0; }		/* just seconds */
			if (n < 1 || mi < 0 || s < 0 || mi > 5999 || s > 359999) { WinAlarm(HWND_DESKTOP, WA_WARNING); return 0; }
		}
		WinDismissDlg(h, n < 1 ? 0 : mi * 60 + s + 1);
		return 0;
	}
	return WinDefDlgProc(h, m, a, b);
}

static HWND menu;
static void popup(int w, int x, int y)
{
	int k = set.dbl ? 2 : 1;
	WinPopupMenu(client[w], client[w], menu, x * k, (win[w].h - y) * k, 0, PU_HCONSTRAIN | PU_VCONSTRAIN | PU_NONE | PU_KEYBOARD | PU_MOUSEBUTTON1 | PU_MOUSEBUTTON2);
}
static HWND newmenu(HWND own) { return WinCreateWindow(own, WC_MENU, "", 0, 0, 0, 0, 0, own, HWND_TOP, 1, 0, 0); }

static void skin_items(HWND s)
{
	int i;
	find_skins();
	item(s, ID_SKIN0, "OwlAmp (built in)", !set.skin[0], 0);
	for (i = 0; i < nskins; i++) { char *q = strrchr(skins[i], '\\'); item(s, ID_SKIN0 + 1 + i, q + 1, !stricmp(skins[i], set.skin), 0); }
}
static void menu_cmd(int w, int id);

void plat_ask(int what, int w, int x, int y)
{
	char b[900];
	int i;
	switch (what) {
	case ASK_FILES: { int was = pl_n;
		if (file_dialog(w, "OwlAmp: open songs", "*", 0, 1, take) && pl_n > was && w == W_MAIN) pl_play(was);
		break; }
	case ASK_DIR: file_dialog(w, "OwlAmp: pick any file, its whole folder is added", "*", 0, 0, fn_dir); break;
	case ASK_LOADLIST: file_dialog(w, "OwlAmp: open a list", "*.m3u", 0, 0, pl_add); break;
	case ASK_SAVELIST: file_dialog(w, "OwlAmp: save the list", "*.m3u", 1, 0, fn_save); break;
	case ASK_URL: ui_message("No streaming yet"); break;
	case ASK_INFO:
		i = pl_cur;
		if (w == W_PL) for (x = 0; x < pl_n; x++) if (pl[x].sel) { i = x; break; }
		if (i < 0 || i >= pl_n) break;
		sprintf(b, "%.255s\n\n%.300s\n\n%ld:%02ld", pl[i].title ? pl[i].title : "(no title)", pl[i].path, pl[i].ms < 0 ? 0 : pl[i].ms / 60000, pl[i].ms < 0 ? 0 : pl[i].ms / 1000 % 60);
		WinMessageBox(HWND_DESKTOP, frame[w], b, "File info", 0, MB_OK | MB_INFORMATION | MB_MOVEABLE);
		break;
	case ASK_PRESETS:
		if (menu) WinDestroyWindow(menu);
		menu = newmenu(client[w]);
		for (i = 0; i < (int)(sizeof preset / sizeof preset[0]); i++) item(menu, ID_PRESET + i, preset[i].n, 0, 0);
		popup(w, x, y);
		break;
	case ASK_JUMP:
		i = (int)WinDlgBox(HWND_DESKTOP, frame[w], jumpproc, NULLHANDLE, DLG_JUMP, 0);
		if (i > 0 && i <= pl_n) pl_play(i - 1);
		break;
	case ASK_JUMPTIME:
		i = (int)WinDlgBox(HWND_DESKTOP, frame[w], timeproc, NULLHANDLE, DLG_TIME, 0);
		if (i > 0 && play_state() != ST_STOP && (play_len() <= 0 || (i - 1) * 1000L < play_len())) play_seek((i - 1) * 1000L);
		break;
	case ASK_ABOUT: menu_cmd(w, ID_ABOUT); break;
	case ASK_SKIN:
		if (menu) WinDestroyWindow(menu);
		menu = newmenu(client[w]);
		skin_items(menu);
		popup(w, x, y);
		break;
	case ASK_MENU: {
		HWND s;
		if (menu) WinDestroyWindow(menu);
		menu = newmenu(client[w]);
		item(menu, ID_FILES, "~Open songs...\tL", 0, 0); item(menu, ID_DIR, "Add a ~folder...\tShift+L", 0, 0);
		item(menu, ID_LOAD, "Open a l~ist...", 0, 0); item(menu, ID_SAVE, "Sa~ve the list...", 0, 0);
		item(menu, 1, 0, 0, 0);
		s = newmenu(menu);
		skin_items(s);
		item(menu, ID_SKINSUB, "~Skins", 0, s);
		item(menu, ID_EQ, "~Equalizer\tAlt+G", win[W_EQ].open, 0); item(menu, ID_PL, "~Playlist\tAlt+E", win[W_PL].open, 0);
		item(menu, ID_DBL, "~Double size\tCtrl+D", set.dbl, 0); item(menu, ID_REMAIN, "Time ~left\tCtrl+T", set.remain, 0);
		item(menu, ID_SHUF, "S~huffle\tS", set.shuffle, 0); item(menu, ID_REP, "~Repeat\tR", set.repeat, 0);
		item(menu, 2, 0, 0, 0);
		item(menu, ID_JUMP, "~Jump to a song...\tJ", 0, 0); item(menu, ID_TIME, "Jump to a ~time...\tCtrl+J", 0, 0);
		item(menu, ID_INFO, "File ~info...\tAlt+3", 0, 0); item(menu, ID_ABOUT, "~About...\tF1", 0, 0); item(menu, ID_EXIT, "E~xit", 0, 0);
		popup(w, x, y);
		break; }
	}
}

static void menu_cmd(int w, int id)
{
	char about[400];
	int i;
	if (id >= ID_SKIN0 && id <= ID_SKIN0 + nskins) { char p[600]; strcpy(p, id == ID_SKIN0 ? "" : skins[id - ID_SKIN0 - 1]); ui_skin(p); return; }
	if (id >= ID_PRESET && id < ID_PRESET + (int)(sizeof preset / sizeof preset[0])) {
		for (i = 0; i < 11; i++) set.eq[i] = preset[id - ID_PRESET].v[i] * 10;
		set.eq_on = 1;
		play_eq(1, set.eq); ui_redraw();
		return;
	}
	switch (id) {
	case ID_FILES: plat_ask(ASK_FILES, W_MAIN, 0, 0); break;
	case ID_DIR: plat_ask(ASK_DIR, w, 0, 0); break;
	case ID_LOAD: plat_ask(ASK_LOADLIST, w, 0, 0); break;
	case ID_SAVE: plat_ask(ASK_SAVELIST, w, 0, 0); break;
	case ID_INFO: plat_ask(ASK_INFO, w, 0, 0); break;
	case ID_EQ: ui_key('g', 0); break;
	case ID_PL: ui_key('e', 0); break;
	case ID_DBL: ui_key('d', MOD_CTRL); break;
	case ID_REMAIN: ui_key('t', MOD_CTRL); break;
	case ID_SHUF: ui_key('s', 0); break;
	case ID_REP: ui_key('r', 0); break;
	case ID_JUMP: ui_key('j', 0); break;
	case ID_TIME: ui_key('j', MOD_CTRL); break;
	case ID_EXIT: plat_quit(); return;
	case ID_ABOUT:
		sprintf(about, "OwlAmp " VERSION " - a music player for OS/2\n\nPlays through MMPM/2, on any sound card it knows.\nRight now: %s%s.\n\nTakes classic skins: put them (folders or .wsz files)\nin the SKINS folder next to OWLAMP.EXE.",
			player_output() ? "through " : "", player_output() ? player_output() : play_state() == ST_STOP ? "not playing" : "no sound device");
		WinMessageBox(HWND_DESKTOP, frame[w], about,
			"About OwlAmp", 0, MB_OK | MB_INFORMATION | MB_MOVEABLE);
		break;
	}
	ui_redraw();
}

void plat_minimize(void) { WinSetWindowPos(frame[W_MAIN], 0, 0, 0, 0, 0, SWP_MINIMIZE); }
void plat_quit(void) { WinPostMsg(client[W_MAIN], WM_QUIT, 0, 0); }

/* ------------------------------------------------------------------ settings: OWLAMP.INI, plain text */
static void ini_name(char *p, const char *n) { sprintf(p, "%s\\%s", home, n); }
static void save(void)
{
	char p[300];
	FILE *f;
	int i;
	ini_name(p, "OWLAMP.M3U"); pl_save(p);
	ini_name(p, "OWLAMP.INI");
	if (!(f = fopen(p, "w"))) return;
	fprintf(f, "skin=%s\ndir=%s\nvol=%d\nbal=%d\nshuffle=%d\nrepeat=%d\nremain=%d\ndouble=%d\nowlwave=%d\nvis=%d\neqon=%d\neqauto=%d\ncur=%d\n",
		set.skin, lastdir, set.vol, set.bal, set.shuffle, set.repeat, set.remain, set.dbl, player_direct, set.vismode, set.eq_on, set.eq_auto, pl_cur);
	for (i = 0; i < 11; i++) fprintf(f, "eq%d=%d\n", i, set.eq[i]);
	for (i = 0; i < W_COUNT; i++) fprintf(f, "win%d=%d %d %d\n", i, win[i].x, win[i].y, win[i].open);
	fclose(f);
}
static int limit(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static int startcur = -1;
static void load(void)
{
	char p[700];
	FILE *f;
	int i;
	set.vol = 80;
	win[W_MAIN].x = 60; win[W_MAIN].y = 60; win[W_EQ].x = 60; win[W_EQ].y = 176; win[W_PL].x = 335; win[W_PL].y = 60;
	win[W_PL].open = win[W_EQ].open = 1;
	ini_name(p, "OWLAMP.INI");
	if (!(f = fopen(p, "r"))) return;
	while (fgets(p, sizeof p, f)) {
		char *v = strchr(p, '=');
		int n;
		if (!v) continue;
		*v++ = 0; v[strcspn(v, "\r\n")] = 0; n = atoi(v);
		if (!strcmp(p, "skin")) { strncpy(set.skin, v, sizeof set.skin - 1); }
		else if (!strcmp(p, "dir")) { strncpy(lastdir, v, sizeof lastdir - 1); }
		else if (!strcmp(p, "vol")) set.vol = limit(n, 0, 100);
		else if (!strcmp(p, "bal")) set.bal = limit(n, -100, 100);
		else if (!strcmp(p, "shuffle")) set.shuffle = n != 0;
		else if (!strcmp(p, "repeat")) set.repeat = n != 0;
		else if (!strcmp(p, "remain")) set.remain = n != 0;
		else if (!strcmp(p, "double")) set.dbl = n != 0;
		else if (!strcmp(p, "owlwave")) player_direct = n != 0;	/* 1 = past MMPM/2, straight to the OwlWave driver */
		else if (!strcmp(p, "vis")) set.vismode = limit(n, 0, 2);
		else if (!strcmp(p, "eqon")) set.eq_on = n != 0;
		else if (!strcmp(p, "eqauto")) set.eq_auto = n != 0;
		else if (!strcmp(p, "cur")) startcur = n;
		else if (!strncmp(p, "eq", 2) && isdigit((unsigned char)p[2])) { i = atoi(p + 2); if (i < 11) set.eq[i] = limit(n, -120, 120); }
		else if (!strncmp(p, "win", 3) && p[3] >= '0' && p[3] < '0' + W_COUNT) {
			i = p[3] - '0';
			sscanf(v, "%d %d %d", &win[i].x, &win[i].y, &win[i].open);
			win[i].x = limit(win[i].x, -200, scrw - 40); win[i].y = limit(win[i].y, 0, scrh - 14);	/* the screen may have shrunk */
		}
	}
	fclose(f);
}

/* ------------------------------------------------------------------ windows */
static MRESULT EXPENTRY proc(HWND h, ULONG m, MPARAM a, MPARAM b)
{
	int w = (int)WinQueryWindowULong(h, 0), k = set.dbl ? 2 : 1;
	switch (m) {
	case WM_ERASEBACKGROUND: return MRFROMLONG(FALSE);
	case WM_PAINT: {
		RECTL r;
		HPS hps = WinBeginPaint(h, NULLHANDLE, &r);
		if (ready && client[w] == h) {
			int H = win[w].h;
			blit(hps, w, limit((int)r.xLeft / k, 0, win[w].w), limit(H - ((int)r.yTop + k - 1) / k, 0, H), limit(((int)r.xRight + k - 1) / k, 0, win[w].w), limit(H - (int)r.yBottom / k, 0, H));
		}
		WinEndPaint(hps);
		return 0; }
	case WM_TIMER: ui_tick(); return 0;
	case WM_ENDED: ui_track_ended(); return 0;
	case WM_NOSOUND: ui_message("No sound device found"); return 0;
	case WM_ACTIVATE: ui_active(w, SHORT1FROMMP(a) != 0); break;
	case WM_BUTTON1DOWN: case WM_BUTTON1UP: case WM_BUTTON1DBLCLK: case WM_BUTTON2DOWN: case WM_MOUSEMOVE: {
		static POINTL last;
		POINTL s;
		int mods = 0, x = (SHORT)SHORT1FROMMP(a), y = (SHORT)SHORT2FROMMP(a);
		s.x = x; s.y = y; WinMapWindowPoints(h, HWND_DESKTOP, &s, 1);
		if (m == WM_MOUSEMOVE) { WinSetPointer(HWND_DESKTOP, WinQuerySysPointer(HWND_DESKTOP, SPTR_ARROW, FALSE)); if (s.x == last.x && s.y == last.y) return MRFROMLONG(TRUE); }
		last = s;
		if (WinGetKeyState(HWND_DESKTOP, VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
		if (WinGetKeyState(HWND_DESKTOP, VK_CTRL) & 0x8000) mods |= MOD_CTRL;
		if (m == WM_BUTTON1DOWN || m == WM_BUTTON1DBLCLK) { WinSetActiveWindow(HWND_DESKTOP, h); WinSetFocus(HWND_DESKTOP, h); WinSetCapture(HWND_DESKTOP, h); }
		if (m == WM_BUTTON1UP) WinSetCapture(HWND_DESKTOP, NULLHANDLE);
		x = x >= 0 ? x / k : -1; y = win[w].h - 1 - (y >= 0 ? y / k : -1);
		ui_mouse(w, m == WM_BUTTON1DOWN ? M_DOWN : m == WM_BUTTON1UP ? M_UP : m == WM_BUTTON1DBLCLK ? M_DBL : m == WM_BUTTON2DOWN ? M_RDOWN : M_MOVE,
			x, y, (int)s.x, scrh - 1 - (int)s.y, mods);
		return MRFROMLONG(TRUE); }
	case WM_CHAR: {
		USHORT f = SHORT1FROMMP(a), vk = SHORT2FROMMP(b), ch = SHORT1FROMMP(b);
		int mods = (f & KC_SHIFT ? MOD_SHIFT : 0) | (f & KC_CTRL ? MOD_CTRL : 0) | (f & KC_ALT ? MOD_ALT : 0), c = 0;
		int sc = CHAR4FROMMP(a);
		if (f & KC_KEYUP) break;
		/* the number pad with Num Lock on comes as a digit and an arrow at once */
		if ((ch & 255) >= '0' && (ch & 255) <= '9' && sc >= 0x47 && sc <= 0x52 && !mods) c = KEY_PAD0 + (ch & 255) - '0';
		else if (f & KC_VIRTUALKEY) switch (vk) {
			case VK_UP: c = KEY_UP; break; case VK_DOWN: c = KEY_DOWN; break; case VK_LEFT: c = KEY_LEFT; break; case VK_RIGHT: c = KEY_RIGHT; break;
			case VK_PAGEUP: c = KEY_PGUP; break; case VK_PAGEDOWN: c = KEY_PGDN; break; case VK_HOME: c = KEY_HOME; break; case VK_END: c = KEY_END; break;
			case VK_DELETE: c = KEY_DEL; break; case VK_ENTER: case VK_NEWLINE: c = KEY_ENTER; break; case VK_ESC: c = 27; break; case VK_SPACE: c = ' '; break; case VK_F1: c = KEY_F1; break;
			case VK_TAB: case VK_BACKTAB:
				if (!(f & KC_CTRL)) { c = 9; break; }
				for (sc = 1; sc < W_COUNT; sc++) if (win[(w + sc) % W_COUNT].open) break;
				if (sc < W_COUNT) WinSetFocus(HWND_DESKTOP, client[(w + sc) % W_COUNT]);
				return MRFROMLONG(TRUE);
		}
		if (!c && ch) c = ch & 255;
		if (c && c < 27 && (f & KC_CTRL)) c += 'a' - 1;
		if (!(ch & 255) && !c && (f & KC_ALT) && sc < 0x33) c = "\0\0001234567890\0\0\0\0qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm"[sc];
		if (c && ui_key(c, mods)) return MRFROMLONG(TRUE);
		break; }
	case WM_HELP: ui_key(KEY_F1, 0); return 0;	/* F1 comes as this, not as a key */
	case WM_COMMAND: menu_cmd(w, SHORT1FROMMP(a)); return 0;
	case DM_DRAGOVER: {
		PDRAGINFO di = (PDRAGINFO)PVOIDFROMMP(a);
		int i, ok = 1, n;
		if (!DrgAccessDraginfo(di)) return MRFROM2SHORT(DOR_NODROPOP, 0);
		n = (int)DrgQueryDragitemCount(di);
		for (i = 0; i < n; i++) if (!DrgVerifyRMF(DrgQueryDragitemPtr(di, i), "DRM_OS2FILE", 0)) ok = 0;
		DrgFreeDraginfo(di);
		return MRFROM2SHORT(ok ? DOR_DROP : DOR_NEVERDROP, DO_COPY); }
	case DM_DROP: {
		PDRAGINFO di = (PDRAGINFO)PVOIDFROMMP(a);
		int i, n, was = pl_n;
		char p[600], nm[300];
		if (!DrgAccessDraginfo(di)) return 0;
		n = (int)DrgQueryDragitemCount(di);
		if (w == W_MAIN) { for (i = 0; i < n; i++) { DrgQueryStrName(DrgQueryDragitemPtr(di, i)->hstrSourceName, sizeof nm, nm); if (!ext_is(nm, ".wsz")) break; } if (i < n) { play_stop(); pl_clear(); was = 0; } }
		for (i = 0; i < n; i++) {
			PDRAGITEM it = DrgQueryDragitemPtr(di, i);
			DrgQueryStrName(it->hstrContainerName, 290, p); DrgQueryStrName(it->hstrSourceName, sizeof nm, nm);
			strcat(p, nm); take(p);
			DrgSendTransferMsg(it->hwndItem, DM_ENDCONVERSATION, MPFROMLONG(it->ulItemID), MPFROMLONG(DMFL_TARGETSUCCESSFUL));
		}
		DrgDeleteDraginfoStrHandles(di); DrgFreeDraginfo(di);
		if (w == W_MAIN && pl_n > was) pl_play(was);
		ui_redraw();
		return 0; }
	case WM_CLOSE: if (w == W_MAIN) plat_quit(); else ui_open(w, 0); return 0;
	}
	return WinDefWindowProc(h, m, a, b);
}

static void song_ended(void) { WinPostMsg(client[W_MAIN], WM_ENDED, 0, 0); }
static void no_sound(void) { WinPostMsg(client[W_MAIN], WM_NOSOUND, 0, 0); }

int main(int argc, char **argv)
{
	static const char *title[W_COUNT] = { "OwlAmp", "OwlAmp Equalizer", "OwlAmp Playlist" };
	HMQ hmq;
	QMSG q;
	PPIB pib;
	PTIB tib;
	HPS hps;
	char p[300], *s;
	int i, n;
	ULONG fl;
	DosGetInfoBlocks(&tib, &pib);
	DosQueryModuleName(pib->pib_hmte, sizeof home, home);
	if ((s = strrchr(home, '\\')) != 0) *s = 0;
	hab = WinInitialize(0); hmq = WinCreateMsgQueue(hab, 60);
	if (!hmq) return 1;
	scrw = (int)WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN); scrh = (int)WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN);
	load();
	player_ended = song_ended; player_nosound = no_sound;
	if (player_init()) { WinMessageBox(HWND_DESKTOP, HWND_DESKTOP, "Not enough memory.", "OwlAmp", 0, MB_OK | MB_ERROR); return 1; }
	skin_init();
	WinRegisterClass(hab, "OwlAmp", proc, 0, 4);
	for (i = 0; i < W_COUNT; i++) {
		fl = FCF_NOBYTEALIGN | (i == W_MAIN ? FCF_TASKLIST | FCF_ICON : 0);
		frame[i] = WinCreateStdWindow(HWND_DESKTOP, 0, &fl, "OwlAmp", (PSZ)title[i], 0, 0, 1 + i, &client[i]);
		if (!frame[i]) return 1;
		WinSetWindowULong(client[i], 0, i);
		if (i) WinSetOwner(frame[i], frame[W_MAIN]);
	}
	WinSetPresParam(client[W_MAIN], PP_FONTNAMESIZE, 7, "8.Helv");
	hps = WinGetPS(client[W_MAIN]); find_colors(hps); WinReleasePS(hps);
	load_font();
	ui_init();
	if (set.skin[0]) { char sk[300]; strcpy(sk, set.skin); if (skin_load(sk)) set.skin[0] = 0; }
	if (argc < 2) { ini_name(p, "OWLAMP.M3U"); pl_add(p); if (startcur >= 0 && startcur < pl_n) pl_cur = startcur; }
	ready = 1;
	for (i = W_COUNT - 1; i >= 0; i--) plat_layout(i);
	WinSetActiveWindow(HWND_DESKTOP, client[W_MAIN]);
	for (i = 1; i < argc; i++) take(argv[i]);
	ui_redraw();
	for (i = 0, n = pl_n; i < argc - 1 && n; i++) if (!ext_is(argv[i + 1], ".wsz")) { pl_play(0); break; }
	WinStartTimer(hab, client[W_MAIN], TICK, 50);
	while (WinGetMsg(hab, &q, 0, 0, 0)) {
		/* Alt+F4 goes to the frame, which ignores it because it has no system menu */
		if (q.msg == WM_SYSCOMMAND && SHORT1FROMMP(q.mp1) == SC_CLOSE)
			for (i = 0; i < W_COUNT; i++) if (q.hwnd == frame[i]) q.hwnd = client[i], q.msg = WM_CLOSE;
		WinDispatchMsg(hab, &q);
	}
	WinStopTimer(hab, client[W_MAIN], TICK);
	save();
	player_exit();
	for (i = W_COUNT - 1; i >= 0; i--) WinDestroyWindow(frame[i]);
	WinDestroyMsgQueue(hmq); WinTerminate(hab);
	return 0;
}
