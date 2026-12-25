/* SPDX-License-Identifier: GPL-2.0-only
 * Copyright (C) 2026 Paul Khoury */
/* skin.c - see skin.h. A sheet a skin leaves out comes from the built-in skin. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include "skin.h"

struct skin skin;
static struct skin builtin;

/* ------------------------------------------------------------------ images */
int img_new(Img *im, int w, int h)
{
	im->w = w; im->h = h; im->stride = (w * 3 + 3) & ~3;
	im->px = calloc(1, (long)im->stride * h + 4);
	return im->px ? 0 : -1;
}
void img_free(Img *im) { free(im->px); memset(im, 0, sizeof *im); }

static int img_copy(Img *d, const Img *s)
{
	if (!s->px) { memset(d, 0, sizeof *d); return 0; }
	if (img_new(d, s->w, s->h)) return -1;
	memcpy(d->px, s->px, (long)s->stride * s->h);
	return 0;
}

void img_fill(Img *im, int x, int y, int w, int h, Rgb c)
{
	int i;
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > im->w) w = im->w - x;
	if (y + h > im->h) h = im->h - y;
	if (w <= 0) return;
	for (; h > 0; h--, y++) {
		unsigned char *p = PIX(im, x, y);
		for (i = 0; i < w; i++, p += 3) { p[0] = (unsigned char)c; p[1] = (unsigned char)(c >> 8); p[2] = (unsigned char)(c >> 16); }
	}
}

void img_blit(Img *d, int x, int y, const Img *s, int sx, int sy, int w, int h)
{
	if (!s->px) return;
	if (x < 0) { sx -= x; w += x; x = 0; }
	if (y < 0) { sy -= y; h += y; y = 0; }
	if (sx < 0 || sy < 0) return;
	if (x + w > d->w) w = d->w - x;
	if (y + h > d->h) h = d->h - y;
	if (sx + w > s->w) w = s->w - sx;
	if (sy + h > s->h) h = s->h - sy;
	if (w <= 0) return;
	for (; h > 0; h--, y++, sy++) memcpy(PIX(d, x, y), PIX(s, sx, sy), w * 3);
}

/* ------------------------------------------------------------------ BMP */
static unsigned g16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned long g32(const unsigned char *p) { return g16(p) | (unsigned long)g16(p + 2) << 16; }

static int mask_shift(unsigned long m) { int s = 0; if (!m) return 0; while (!(m & 1)) { m >>= 1; s++; } return s; }
static int unmask(unsigned long v, unsigned long m)
{
	int s = mask_shift(m);
	m >>= s;
	return m ? (int)((v & (m << s)) >> s) * 255 / (int)m : 0;
}

int bmp_decode(const unsigned char *b, long n, Img *out)
{
	unsigned long hs, off, comp = 0, used = 0, mr = 0x7c00, mg = 0x3e0, mb = 0x1f;
	unsigned char pal[256][3];
	int bits, x, y, i, ncol, esz, top = 0;
	long w, h, stride;
	const unsigned char *p;
	memset(out, 0, sizeof *out);
	if (n < 26 || b[0] != 'B' || b[1] != 'M') return -1;
	off = g32(b + 10); hs = g32(b + 14);
	if (hs == 12) { w = g16(b + 18); h = g16(b + 20); bits = g16(b + 24); }
	else {
		if (hs < 16 || n < 14 + (long)hs || hs > 1000) return -1;
		w = (long)g32(b + 18); h = (long)(int)g32(b + 22); bits = g16(b + 28);
		if (hs >= 20) comp = g32(b + 30);
		if (hs >= 36) used = g32(b + 46);
	}
	if (h < 0) { h = -h; top = 1; }
	if (w < 1 || h < 1 || w > 4096 || h > 4096 || (long)off >= n) return -1;
	if (comp > 3 || (comp == 3 && bits != 16 && bits != 32)) return -1;
	esz = hs == 12 ? 3 : 4;
	memset(pal, 0, sizeof pal);
	if (bits <= 8) {
		ncol = used && used < 256 ? (int)used : 1 << bits;
		for (i = 0; i < ncol && 14 + (long)hs + (i + 1) * esz <= n; i++) memcpy(pal[i], b + 14 + hs + i * esz, 3);
	} else if (bits == 32) { mr = 0xff0000UL; mg = 0xff00; mb = 0xff; }
	if (comp == 3 && 14 + 52 <= n) { mr = g32(b + 54); mg = g32(b + 58); mb = g32(b + 62); }
	if (img_new(out, (int)w, (int)h)) return -1;
	p = b + off;
	if (comp == 1 || comp == 2) {		/* RLE8 / RLE4, always bottom-up */
		const unsigned char *e = b + n;
		x = y = 0;
		while (p + 1 < e && y < h) {
			int c = *p++, v = *p++;
			if (c) {
				for (i = 0; i < c && x < w; i++, x++) memcpy(out->px + (long)y * out->stride + x * 3, pal[comp == 1 ? v : i & 1 ? v & 15 : v >> 4], 3);
			} else if (v == 0) { x = 0; y++; }
			else if (v == 1) break;
			else if (v == 2) { if (p + 1 >= e) break; x += p[0]; y += p[1]; p += 2; }
			else {
				int nb = comp == 1 ? v : (v + 1) / 2;
				if (p + nb > e) break;
				for (i = 0; i < v; i++, x++)
					if (x < w) memcpy(out->px + (long)y * out->stride + x * 3, pal[comp == 1 ? p[i] : i & 1 ? p[i / 2] & 15 : p[i / 2] >> 4], 3);
				p += (nb + 1) & ~1;
			}
		}
		return 0;
	}
	if (bits != 1 && bits != 4 && bits != 8 && bits != 16 && bits != 24 && bits != 32) { img_free(out); return -1; }
	stride = (w * bits + 31) / 32 * 4;
	for (y = 0; y < h; y++) {
		unsigned char *o = top ? PIX(out, 0, y) : out->px + (long)y * out->stride;
		const unsigned char *r = p + y * stride;
		if (r + (w * bits + 7) / 8 > b + n) break;	/* cut short: the rest stays black */
		if (bits == 24) { memcpy(o, r, w * 3); continue; }
		for (x = 0; x < w; x++, o += 3) {
			if (bits <= 8) memcpy(o, pal[bits == 8 ? r[x] : bits == 4 ? (x & 1 ? r[x / 2] & 15 : r[x / 2] >> 4) : r[x / 8] >> (7 - x % 8) & 1], 3);
			else {
				unsigned long v = bits == 16 ? g16(r + x * 2) : g32(r + x * 4);
				o[0] = (unsigned char)unmask(v, mb); o[1] = (unsigned char)unmask(v, mg); o[2] = (unsigned char)unmask(v, mr);
			}
		}
	}
	return 0;
}

/* ------------------------------------------------------------------ inflate (RFC 1951) */
struct inf { const unsigned char *in, *end; unsigned long bits; int nb; unsigned char *out; long n, cap; int bad; };

static int ibits(struct inf *s, int n)
{
	int v;
	while (s->nb < n) {
		if (s->in >= s->end) { s->bad = 1; return 0; }
		s->bits |= (unsigned long)*s->in++ << s->nb; s->nb += 8;
	}
	v = (int)(s->bits & ((1UL << n) - 1));
	s->bits >>= n; s->nb -= n;
	return v;
}

struct huff { short count[16], sym[288]; };
static void hbuild(struct huff *h, const unsigned char *len, int n)
{
	short off[16];
	int i;
	memset(h->count, 0, sizeof h->count);
	for (i = 0; i < n; i++) h->count[len[i]]++;
	h->count[0] = 0;
	off[1] = 0;
	for (i = 1; i < 15; i++) off[i + 1] = off[i] + h->count[i];
	for (i = 0; i < n; i++) if (len[i]) h->sym[off[len[i]]++] = (short)i;
}
static int hget(struct inf *s, const struct huff *h)
{
	int code = 0, first = 0, idx = 0, l;
	for (l = 1; l <= 15; l++) {
		code |= ibits(s, 1);
		if (s->bad) return -1;
		if (code - h->count[l] < first) return h->sym[idx + code - first];
		idx += h->count[l]; first = (first + h->count[l]) << 1; code <<= 1;
	}
	s->bad = 1;
	return -1;
}

static int inflate_(const unsigned char *in, long inlen, unsigned char *out, long outlen)
{
	static const short lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
	static const char lx[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
	static const short db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
	static const char dx[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
	static const unsigned char ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
	static struct huff hl, hd;
	struct inf s;
	unsigned char len[320];
	int last, type, i, n;
	memset(&s, 0, sizeof s);
	s.in = in; s.end = in + inlen; s.out = out; s.cap = outlen;
	do {
		last = ibits(&s, 1); type = ibits(&s, 2);
		if (type == 0) {
			s.nb = 0; s.bits = 0;
			if (s.end - s.in < 4) return -1;
			n = g16(s.in); s.in += 4;
			if (s.end - s.in < n || s.cap - s.n < n) return -1;
			memcpy(s.out + s.n, s.in, n); s.n += n; s.in += n;
			continue;
		}
		if (type == 3 || s.bad) return -1;
		if (type == 1) {
			for (i = 0; i < 288; i++) len[i] = (unsigned char)(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
			hbuild(&hl, len, 288);
			for (i = 0; i < 30; i++) len[i] = 5;
			hbuild(&hd, len, 30);
		} else {
			int nl = ibits(&s, 5) + 257, nd = ibits(&s, 5) + 1, nc = ibits(&s, 4) + 4;
			if (nl > 286 || nd > 30) return -1;
			memset(len, 0, 19);
			for (i = 0; i < nc; i++) len[ord[i]] = (unsigned char)ibits(&s, 3);
			hbuild(&hl, len, 19);
			for (i = 0; i < nl + nd; ) {
				int c = hget(&s, &hl), r, v = 0;
				if (c < 0) return -1;
				if (c < 16) { len[i++] = (unsigned char)c; continue; }
				if (c == 16) { if (!i) return -1; v = len[i - 1]; r = 3 + ibits(&s, 2); }
				else r = c == 17 ? 3 + ibits(&s, 3) : 11 + ibits(&s, 7);
				if (i + r > nl + nd) return -1;
				while (r--) len[i++] = (unsigned char)v;
			}
			{	unsigned char d[32];
				memcpy(d, len + nl, nd);
				hbuild(&hl, len, nl); hbuild(&hd, d, nd); }
		}
		for (;;) {
			int c = hget(&s, &hl);
			long dist;
			if (c < 0) return -1;
			if (c < 256) { if (s.n >= s.cap) return -1; s.out[s.n++] = (unsigned char)c; continue; }
			if (c == 256) break;
			c -= 257;
			if (c >= 29) return -1;
			n = lb[c] + ibits(&s, lx[c]);
			c = hget(&s, &hd);
			if (c < 0 || c >= 30) return -1;
			dist = db[c] + ibits(&s, dx[c]);
			if (s.bad || dist > s.n || s.cap - s.n < n) return -1;
			while (n--) { s.out[s.n] = s.out[s.n - dist]; s.n++; }
		}
	} while (!last);
	return s.n == s.cap ? 0 : -1;
}

/* ------------------------------------------------------------------ the files of a skin */
static int ieq(const char *a, const char *b)
{
	while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
	return tolower((unsigned char)*a) == tolower((unsigned char)*b);
}
static const char *base(const char *p)
{
	const char *b = p;
	for (; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
	return b;
}

static unsigned char *slurp(const char *path, long *n)
{
	FILE *f = fopen(path, "rb");
	unsigned char *b = 0;
	if (!f) return 0;
	fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
	if (*n > 0 && *n < 32000000L && (b = malloc(*n + 1))) {
		if ((long)fread(b, 1, *n, f) != *n) { free(b); b = 0; }
		else b[*n] = 0;
	}
	fclose(f);
	return b;
}

static unsigned char *zip;		/* the archive being read, or 0 for a directory */
static long ziplen;
static const char *skindir;

/* the skin's file of that name, whatever its case (and, in an archive, its directory); malloc'd, 0-terminated */
static unsigned char *get(const char *name, long *n)
{
	if (zip) {
		long i, at;
		int cnt;
		for (i = ziplen - 22; i >= 0 && i > ziplen - 66000L; i--) if (!memcmp(zip + i, "PK\5\6", 4)) break;
		if (i < 0 || i <= ziplen - 66000L) return 0;
		cnt = g16(zip + i + 10); at = (long)g32(zip + i + 16);
		while (cnt-- && at >= 0 && at + 46 <= ziplen && !memcmp(zip + at, "PK\1\2", 4)) {
			const unsigned char *c = zip + at;
			int nl = g16(c + 28), m = g16(c + 10);
			long cs = (long)g32(c + 20), us = (long)g32(c + 24), lo = (long)g32(c + 42);
			char fn[260];
			if (at + 46 + nl > ziplen) break;
			memcpy(fn, c + 46, nl < 259 ? nl : 259); fn[nl < 259 ? nl : 259] = 0;
			at += 46 + nl + g16(c + 30) + g16(c + 32);
			if (!ieq(base(fn), name)) continue;
			if (lo >= 0 && lo + 30 <= ziplen && us > 0 && us < 32000000L && cs > 0) {
				long d = lo + 30 + g16(zip + lo + 26) + g16(zip + lo + 28);
				unsigned char *o;
				if (d + cs > ziplen || !(o = malloc(us + 1))) return 0;
				if (m == 0 && cs == us) memcpy(o, zip + d, us);
				else if (m != 8 || inflate_(zip + d, cs, o, us)) { free(o); return 0; }
				o[us] = 0; *n = us;
				return o;
			}
			return 0;
		}
		return 0;
	} else {
		DIR *d = opendir(skindir);
		struct dirent *e;
		char p[700];
		unsigned char *r = 0;
		if (!d) return 0;
		while ((e = readdir(d)) != 0)
			if (ieq(e->d_name, name)) { sprintf(p, "%.400s/%.255s", skindir, e->d_name); r = slurp(p, n); break; }
		closedir(d);
		return r;
	}
}

static void read_viscolor(struct skin *k)
{
	long n;
	char *b = (char *)get("viscolor.txt", &n), *p = b, *e;
	int i;
	for (i = 0; p && *p && i < 24; p = e) {
		int v[3], j = 0;
		e = p + strcspn(p, "\r\n");
		while (p < e && j < 3) {
			if (*p == '/') break;
			if (isdigit((unsigned char)*p)) { v[j++] = (int)strtol(p, &p, 10) & 255; continue; }
			p++;
		}
		if (j == 3) k->vis[i++] = RGB_(v[0], v[1], v[2]);
		e += strspn(e, "\r\n");
	}
	free(b);
}

static void read_pledit(struct skin *k)
{
	static const char *key[4] = { "Normal", "Current", "NormalBG", "SelectedBG" };
	Rgb *to[4];
	long n;
	char *b = (char *)get("pledit.txt", &n), *p, *e;
	int i;
	to[0] = &k->pl_normal; to[1] = &k->pl_current; to[2] = &k->pl_bg; to[3] = &k->pl_selbg;
	for (p = b; p && *p; p = e) {
		char w[40];
		e = p + strcspn(p, "\r\n");
		while (*p == ' ' || *p == '\t') p++;
		for (i = 0; i < 39 && isalpha((unsigned char)p[i]); i++) w[i] = p[i];
		w[i] = 0; p += i;
		while (p < e && (*p == ' ' || *p == '\t')) p++;
		if (p < e && *p == '=') {
			p++;
			while (p < e && !isxdigit((unsigned char)*p)) p++;
			for (i = 0; i < 4; i++) if (ieq(w, key[i])) *to[i] = strtoul(p, 0, 16) & 0xffffffUL;
		}
		e += strspn(e, "\r\n");
	}
	free(b);
}

static void skin_free(struct skin *k) { int i; for (i = 0; i < S_COUNT; i++) img_free(&k->s[i]); }

int skin_load(const char *path)
{
	static const char *file[S_COUNT] = { "main.bmp", "titlebar.bmp", "cbuttons.bmp", "shufrep.bmp", "monoster.bmp", "playpaus.bmp",
		"numbers.bmp", "nums_ex.bmp", "posbar.bmp", "volume.bmp", "balance.bmp", "text.bmp", "eqmain.bmp", "eq_ex.bmp", "pledit.bmp" };
	struct skin k;
	long n;
	int i, found = 0;
	unsigned char *b;
	char *q;
	memset(&k, 0, sizeof k);
	memcpy(k.vis, builtin.vis, sizeof k.vis);
	k.pl_normal = builtin.pl_normal; k.pl_current = builtin.pl_current; k.pl_bg = builtin.pl_bg; k.pl_selbg = builtin.pl_selbg;
	zip = 0; skindir = path;
	if (path[0]) {
		DIR *d = opendir(path);
		if (d) closedir(d);
		else if (!(zip = slurp(path, &ziplen))) return -1;
		for (i = 0; i < S_COUNT; i++)
			if ((b = get(file[i], &n)) != 0) {
				if (!bmp_decode(b, n, &k.s[i])) found++;
				free(b);
			}
		if (found) { read_viscolor(&k); read_pledit(&k); }
		free(zip); zip = 0;
		if (!found) return -1;
	}
	/* a skin without balance.bmp uses the middle of its volume.bmp; without nums_ex.bmp its numbers.bmp has no minus */
	if (!k.s[S_BALANCE].px && k.s[S_VOLUME].px) img_copy(&k.s[S_BALANCE], &k.s[S_VOLUME]);
	for (i = 0; i < S_COUNT; i++)
		if (!k.s[i].px && !((i == S_NUMS_EX || i == S_EQ_EX) && found) && img_copy(&k.s[i], &builtin.s[i])) { skin_free(&k); return -1; }
	strncpy(k.name, path[0] ? base(path) : "OwlAmp", sizeof k.name - 1);
	if ((q = strrchr(k.name, '.')) != 0 && (ieq(q, ".wsz") || ieq(q, ".zip"))) *q = 0;
	skin_free(&skin);
	skin = k;
	return 0;
}

void skin_init(void) { defskin_draw(&builtin); skin_load(""); }
