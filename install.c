/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* install.c - puts OwlAmp on the machine. It copies from the folder it is in itself, wherever that is, to
   whatever folder is asked for; it touches no CONFIG.SYS and needs no restart.
   INSTALL            shows the window
   INSTALL path /Q    installs there without asking anything (exit code 0 = done)
   INSTALL /R /Q      removes it again */
#define INCL_DOS
#define INCL_DOSERRORS
#define INCL_WIN
#define INCL_WINWORKPLACE
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "install.h"

#define OBJ "<OWLAMP>"
/* what is copied; must = 0 for things a package may lack. INSTALL.EXE goes along, to remove it with later */
static const struct { const char *name; int must; } file[] = {
	{ "OWLAMP.EXE", 1 }, { "README.TXT", 0 }, { "LICENSE.TXT", 0 }, { "INSTALL.EXE", 0 }
};
#define FILES (sizeof file / sizeof file[0])
static char from[CCHMAXPATH], err[600];
static int quiet;

static int exists(const char *p) { FILESTATUS3 s; return DosQueryPathInfo((PSZ)p, FIL_STANDARD, &s, sizeof s) == 0; }

static int clean(char *p)	/* tidy a folder name; 0 = usable */
{
	char full[CCHMAXPATH], *e;
	while (*p == ' ') memmove(p, p + 1, strlen(p));
	for (e = p + strlen(p); e > p && e[-1] == ' '; ) *--e = 0;
	if (!*p) return -1;
	if (strlen(p) == 2 && p[1] == ':') strcat(p, "\\");
	if (DosQueryPathInfo((PSZ)p, FIL_QUERYFULLNAME, full, sizeof full)) return -1;
	if (strlen(full) > 200) return -1;
	strcpy(p, full);
	e = p + strlen(p);
	if (e - p > 3 && e[-1] == '\\') e[-1] = 0;
	return 0;
}

static ULONG makedir(const char *p)	/* with the folders above it */
{
	char b[CCHMAXPATH], *s;
	FILESTATUS3 st;
	ULONG rc = 0;
	strcpy(b, p);
	for (s = b + 3; ; s++) if (!*s || *s == '\\') {
		char c = *s;
		*s = 0;
		if (s > b + 3 && !exists(b) && (rc = DosCreateDir(b, 0)) != 0) return rc;
		*s = c;
		if (!c) break;
	}
	if (strlen(p) <= 3) return 0;
	rc = DosQueryPathInfo((PSZ)p, FIL_STANDARD, &st, sizeof st);
	return rc ? rc : st.attrFile & FILE_DIRECTORY ? 0 : ERROR_PATH_NOT_FOUND;
}

static const char *why(ULONG rc)
{
	static char b[80];
	switch (rc) {
	case ERROR_SHARING_VIOLATION: case ERROR_ACCESS_DENIED: return "It is in use or write-protected. If OwlAmp is running, close it and try again.";
	case ERROR_WRITE_PROTECT: return "The disk is write-protected.";
	case ERROR_DISK_FULL: return "The disk is full.";
	case ERROR_NOT_READY: return "The drive is not ready.";
	case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_DRIVE: return "There is no such drive or folder.";
	}
	sprintf(b, "OS/2 error %lu.", rc); return b;
}

static void join(char *o, const char *d, const char *n) { sprintf(o, "%s%s%s", d, d[strlen(d) - 1] == '\\' ? "" : "\\", n); }

static void writable(const char *p)
{
	FILESTATUS3 s;
	if (DosQueryPathInfo((PSZ)p, FIL_STANDARD, &s, sizeof s) || !(s.attrFile & FILE_READONLY)) return;
	s.attrFile &= ~FILE_READONLY; DosSetPathInfo((PSZ)p, FIL_STANDARD, &s, sizeof s, 0);
}

static int install(char *to, int desk, int assoc)
{
	char a[CCHMAXPATH + 20], b[CCHMAXPATH + 20], set[900];
	unsigned i;
	ULONG rc;
	if (clean(to)) { strcpy(err, "That is not a folder name I can use."); return -1; }
	join(a, from, "OWLAMP.EXE");
	if (!exists(a)) { sprintf(err, "OWLAMP.EXE is not next to INSTALL.EXE (in %s). Unpack the whole package first.", from); return -1; }
	if ((rc = makedir(to)) != 0) { sprintf(err, "Can't make the folder %s. %s", to, why(rc)); return -1; }
	if (stricmp(from, to)) for (i = 0; i < FILES; i++) {
		join(a, from, file[i].name); join(b, to, file[i].name);
		if (!exists(a) && !file[i].must) continue;
		writable(b);
		if ((rc = DosCopy(a, b, DCPY_EXISTING)) != 0) { sprintf(err, "Can't write %s. %s", b, why(rc)); return -1; }
		writable(b);	/* a file from a CD-ROM is read-only; the copy need not be */

	}
	join(b, to, "SKINS"); makedir(b);
	PrfWriteProfileString(HINI_USERPROFILE, "OwlAmp", "Path", to);
	if (desk) {
		join(b, to, "OWLAMP.EXE");
		sprintf(set, "EXENAME=%s;STARTUPDIR=%s;PROGTYPE=PM;%sOBJECTID=" OBJ ";", b, to, assoc ? "ASSOCFILTER=*.MP3,*.MP2,*.M3U;" : "ASSOCFILTER=;");
		/* in a STARTUP.CMD the desktop may not be there yet */
		for (i = 0; !WinCreateObject("WPProgram", "OwlAmp", set, "<WP_DESKTOP>", CO_REPLACEIFEXISTS) && i < (quiet ? 60 : 3); i++) DosSleep(1000);
		if (!WinQueryObject(OBJ)) { sprintf(err, "OwlAmp is in %s, but the desktop would not take the icon.", to); return -1; }
	}
	return 0;
}

static int where(char *p)	/* where it was installed the last time */
{
	ULONG n = PrfQueryProfileString(HINI_USERPROFILE, "OwlAmp", "Path", "", p, CCHMAXPATH);
	return n > 1 && *p;
}

static int remove_it(void)	/* only what OwlAmp put there; skins and anything else stay */
{
	static const char *own[] = { "OWLAMP.INI", "OWLAMP.M3U" };
	char d[CCHMAXPATH], b[CCHMAXPATH + 20];
	unsigned i;
	ULONG rc;
	if (!where(d)) { strcpy(err, "OwlAmp is not installed, as far as I know."); return -1; }
	join(b, d, "OWLAMP.EXE");
	rc = DosDelete(b);
	if (rc && rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND) { sprintf(err, "Can't delete %s. %s", b, why(rc)); return -1; }
	for (i = 1; i < FILES; i++) { join(b, d, file[i].name); DosDelete(b); }
	for (i = 0; i < 2; i++) { join(b, d, own[i]); DosDelete(b); }
	{ HOBJECT o = WinQueryObject(OBJ); if (o) WinDestroyObject(o); }
	PrfWriteProfileString(HINI_USERPROFILE, "OwlAmp", 0, 0);
	join(b, d, "SKINS"); DosDeleteDir(b);
	rc = DosDeleteDir(d);		/* both only go when empty */
	sprintf(err, rc ? "OwlAmp is gone. The folder %s stays, because there is still something in it." : "OwlAmp is gone.", d);
	return 0;
}

static void places(HWND h)	/* every local hard drive, the boot drive first; the last place before all of them */
{
	char b[CCHMAXPATH];
	ULONG cur, map, boot = 3, i, k;
	int had = 0;
	if (where(b)) { WinSendDlgItemMsg(h, ID_WHERE, LM_INSERTITEM, MPFROMSHORT(LIT_END), MPFROMP(b)); had = 1; WinSetDlgItemText(h, ID_WHERE, b); }
	else WinEnableWindow(WinWindowFromID(h, ID_REMOVE), FALSE);
	DosQuerySysInfo(QSV_BOOT_DRIVE, QSV_BOOT_DRIVE, &boot, sizeof boot);
	DosQueryCurrentDisk(&cur, &map);
	for (k = 0; k < 27; k++) {
		char d[4], p[CCHMAXPATH];
		BYTE q[sizeof(FSQBUFFER2) + 3 * CCHMAXPATH];
		FSQBUFFER2 *f = (FSQBUFFER2 *)q;
		ULONG n = sizeof q;
		i = k ? k : boot;
		if ((k && i == boot) || i < 3 || !(map >> (i - 1) & 1)) continue;
		sprintf(d, "%c:", (char)('A' + i - 1)); sprintf(p, "%s\\OWLAMP", d);
		if (DosQueryFSAttach(d, 0, FSAIL_QUERYNAME, f, &n) || f->iType != FSAT_LOCALDRV) continue;
		if (!strcmp(f->szName + f->cbName + 1, "CDFS")) continue;
		if (had && !stricmp(p, b)) continue;
		WinSendDlgItemMsg(h, ID_WHERE, LM_INSERTITEM, MPFROMSHORT(LIT_END), MPFROMP(p));
		if (!had) { WinSetDlgItemText(h, ID_WHERE, p); had = 1; *b = 0; }
	}
}

static void say(HWND h, const char *s, int bad) { WinMessageBox(HWND_DESKTOP, h, (PSZ)s, "OwlAmp", 0, MB_OK | MB_MOVEABLE | (bad ? MB_ERROR : MB_INFORMATION)); }

static MRESULT EXPENTRY dlg(HWND h, ULONG m, MPARAM a, MPARAM b)
{
	switch (m) {
	case WM_INITDLG: {
		SWP s;
		RECTL r = { 8, 28, 242, 78 };	/* the list hangs down over the check boxes when open */
		HPOINTER ic = WinLoadPointer(HWND_DESKTOP, 0, 1);
		WinSendMsg(h, WM_SETICON, MPFROMLONG(ic), 0);
		WinMapDlgPoints(h, (PPOINTL)&r, 2, TRUE);
		WinCreateWindow(h, WC_COMBOBOX, "", WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN, r.xLeft, r.yBottom, r.xRight - r.xLeft, r.yTop - r.yBottom, h, HWND_TOP, ID_WHERE, 0, 0);
		WinSendDlgItemMsg(h, ID_WHERE, EM_SETTEXTLIMIT, MPFROMSHORT(200), 0);
		WinCheckButton(h, ID_DESK, 1); WinCheckButton(h, ID_ASSOC, 1);
		places(h);
		WinQueryWindowPos(h, &s);
		WinSetWindowPos(h, 0, (WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN) - s.cx) / 2, (WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN) - s.cy) / 2, 0, 0, SWP_MOVE);
		WinSetFocus(HWND_DESKTOP, WinWindowFromID(h, DID_OK));
		return MRFROMLONG(TRUE); }
	case WM_CONTROL:
		if (SHORT1FROMMP(a) == ID_DESK) WinEnableWindow(WinWindowFromID(h, ID_ASSOC), WinQueryButtonCheckstate(h, ID_DESK));
		return 0;
	case WM_COMMAND: {
		char p[CCHMAXPATH], t[CCHMAXPATH + 80];
		switch (SHORT1FROMMP(a)) {
		case DID_OK:
			WinQueryDlgItemText(h, ID_WHERE, sizeof p, p);
			WinSetDlgItemText(h, ID_STATUS, "Copying...");
			if (install(p, WinQueryButtonCheckstate(h, ID_DESK), WinQueryButtonCheckstate(h, ID_ASSOC))) { WinSetDlgItemText(h, ID_STATUS, ""); say(h, err, 1); return 0; }
			sprintf(t, "OwlAmp is installed in %s.", p); say(h, t, 0);
			WinDismissDlg(h, 0); return 0;
		case ID_REMOVE:
			if (!where(p)) return 0;
			sprintf(t, "Remove OwlAmp from %s?\nYour skins and songs stay.", p);
			if (WinMessageBox(HWND_DESKTOP, h, t, "OwlAmp", 0, MB_YESNO | MB_ICONQUESTION | MB_MOVEABLE) != MBID_YES) return 0;
			if (remove_it()) { say(h, err, 1); return 0; }
			say(h, err, 0); WinDismissDlg(h, 0); return 0;
		case DID_CANCEL: WinDismissDlg(h, 0); return 0;
		}
		return 0; }
	}
	return WinDefDlgProc(h, m, a, b);
}

int main(int argc, char **argv)
{
	HAB hab = WinInitialize(0);
	HMQ hmq = WinCreateMsgQueue(hab, 0);
	PTIB tib;
	PPIB pib;
	char *s, to[CCHMAXPATH] = "";
	int i, rem = 0, rc = 0;
	if (!hmq) return 1;
	DosGetInfoBlocks(&tib, &pib);
	DosQueryModuleName(pib->pib_hmte, sizeof from, from);
	if ((s = strrchr(from, '\\')) != 0) *s = 0;
	if (strlen(from) == 2) strcat(from, "\\");
	DosError(FERR_DISABLEHARDERR);
	for (i = 1; i < argc; i++) {
		if (!stricmp(argv[i], "/Q")) quiet = 1; else if (!stricmp(argv[i], "/R")) rem = 1;
		else if (argv[i][0] != '/' && strlen(argv[i]) < 200) strcpy(to, argv[i]);
	}
	if (quiet && rem) rc = remove_it() != 0;
	else if (quiet) rc = !*to ? 1 : install(to, 1, 1) != 0;
	else if (WinDlgBox(HWND_DESKTOP, HWND_DESKTOP, dlg, 0, DLG, 0) == DID_ERROR) {
		sprintf(err, "The window won't open (error %lx). INSTALL folder /Q installs without it.", WinGetLastError(hab) & 0xffff);
		WinMessageBox(HWND_DESKTOP, HWND_DESKTOP, err, "OwlAmp", 0, MB_OK | MB_ERROR); rc = 1;
	}
	WinDestroyMsgQueue(hmq); WinTerminate(hab);
	return rc;
}
