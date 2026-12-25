#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Paul Khoury
"""mkico.py OUT.ico - OS/2 icon (bitmap array of colour icons) from owlamp-small.svg; needs rsvg-convert and ImageMagick.
16x16 and 20x20 are drawn by hand below. Each size comes in 256 and in 16 colours."""
import struct, subprocess, sys, os
os.chdir(os.path.dirname(os.path.abspath(__file__)))
VGA = [(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),(128,128,128),
       (204,204,204),(255,0,0),(0,255,0),(255,255,0),(0,0,255),(255,0,255),(0,255,255),(255,255,255)]
C = {'.': None, 'k': (42,26,16), 'b': (122,78,45), 'g': (138,148,168), 'u': (43,108,176), 'w': (243,227,195), 'y': (255,197,49), 'o': (242,155,29), 'l': (143,192,240)}
C16 = {(42,26,16): 0, (122,78,45): 3, (138,148,168): 8, (43,108,176): 12, (243,227,195): 15, (255,197,49): 11, (242,155,29): 11, (143,192,240): 14, (20,12,6): 0}
TINY = """
.kk..........kk.
.kbkkkkkkkkkkbk.
.kbkggggggggkbk.
..kgkkkkkkkkgk..
.kgkbbbbbbbbkgk.
.kgkbbbbbbbbkgk.
kkkkkkkbbkkkkkkk
kuukwwwkkwwwkuuk
kuukyykwwyykkuuk
kuukyykwwyykkuuk
kuukwwwoowwwkuuk
kkkkbbboobbbkkkk
..kbbbbbbbbbbk..
..kbbbbbbbbbbk..
...kbbbbbbbbk...
....kkkkkkkk....
""".split()

SMALL = """
..kk............kk..
..kbkk........kkbk..
..kbbkkkkkkkkkkbbk..
..kbkggggggggggkbk..
...kggkkkkkkkkggk...
..kggkbbbbbbbbkggk..
..kgkbbbbbbbbbbkgk..
.kkgkbbbbbbbbbbkgkk.
kkkkkkkkkbbkkkkkkkkk
kuuukwwwwkkwwwwkuuuk
kluukkkkkkkkkkkkuulk
kluukyykkwwyykkkuulk
kuuukyykkwwyykkkuuuk
kuuukwwwwoowwwwkuuuk
kkkkkbkkbooobkkkkkkk
...kbbbbbkobbbbbk...
...kbbbbbbbbbbbbk...
....kbbbbbbbbbbk....
.....kkbbbbbbkk.....
.......kkkkkk.......
""".split()

def render(n):
    if n == 20: return [[C[c] for c in r] for r in SMALL]
    if n == 16: return [[C[c] for c in r] for r in TINY]
    png = subprocess.run(['rsvg-convert', '-w', str(n), 'owlamp-small.svg'], capture_output=True, check=True).stdout
    raw = subprocess.run(['convert', 'png:-', '-depth', '8', 'rgba:-'], input=png, capture_output=True, check=True).stdout
    out = []
    for y in range(n):
        row = []
        for x in range(n):
            r, g, b, a = raw[(y * n + x) * 4:][:4]
            row.append((r, g, b) if a >= 128 else None)
        out.append(row)
    return out

def near(c, pal): return min(range(len(pal)), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, pal[i])))

def pack(rows, bpp):
    n = len(rows); st = (n * bpp + 31) // 32 * 4; d = bytearray()
    for r in reversed(rows):
        v = 0
        for c in r: v = v << bpp | c
        d += (v << (st * 8 - n * bpp)).to_bytes(st, 'big')
    return bytes(d)

def icon(n, bpp):
    px = render(n)
    if bpp == 4:
        pal = VGA
        def idx(c):
            m = min(C16, key=lambda k: sum((a - b) ** 2 for a, b in zip(c, k)))
            return C16[m]
    else:
        pal = sorted({c for r in px for c in r if c})
        pal = [(0, 0, 0)] + [c for c in pal if c != (0, 0, 0)]
        while len(pal) > 256:       # merge what looks the same
            pal = [(0, 0, 0)] + sorted({tuple(v & 0xf0 | v >> 4 for v in c) for c in pal[1:]} - {(0, 0, 0)})
        pal += [(0, 0, 0)] * (256 - len(pal))
        def idx(c): return near(c, pal)
    color = pack([[idx(c) if c else 0 for c in r] for r in px], bpp)
    a = pack([[0 if c else 1 for c in r] for r in px], 1)       # 1 = transparent
    mask = b'\0' * len(a) + a                                    # the XOR half comes first
    return n, bpp, pal, mask, color

def build(items):
    # headers first, then the bits. OS/2 1.x style headers (12 bytes, 3-byte colours) work on every version.
    hdr = []
    for n, bpp, pal, mask, color in items:
        hdr.append(14 + 26 + 6 + 26 + 3 * len(pal))
    total = sum(hdr); pos = 0; bits = total; out = b''; data = b''
    for k, (n, bpp, pal, mask, color) in enumerate(items):
        nxt = 0 if k == len(items) - 1 else pos + hdr[k]
        out += struct.pack('<2sIIHH', b'BA', 40, nxt, 0, 0)
        out += struct.pack('<2sIhhI', b'CI', 26, n // 2, n // 2, bits + len(data)) + struct.pack('<IHHHH', 12, n, n * 2, 1, 1) + bytes([0, 0, 0, 255, 255, 255])
        data += mask
        out += struct.pack('<2sIhhI', b'CI', 26, n // 2, n // 2, bits + len(data)) + struct.pack('<IHHHH', 12, n, n, 1, bpp) + b''.join(bytes((c[2], c[1], c[0])) for c in pal)
        data += color
        pos += hdr[k]
    return out + data

if __name__ == '__main__':
    items = [icon(n, b) for b in (4, 8) for n in (32, 40, 16, 20)]
    open(sys.argv[1], 'wb').write(build(items))
    if len(sys.argv) > 2:       # preview.ppm of all of them
        W = 45 * 8; H = 48 * 6; o = bytearray(b'\xcc' * (W * H * 3))
        for k, (n, bpp, pal, mask, color) in enumerate(items):
            st = (n * bpp + 31) // 32 * 4; px = render(n)
            for y in range(n):
                r = int.from_bytes(color[(n - 1 - y) * st:][:st], 'big') >> (st * 8 - n * bpp)
                for x in range(n):
                    if px[y][x]:
                        c = pal[r >> ((n - 1 - x) * bpp) & ((1 << bpp) - 1)]
                        i = ((y + 2) * W + k * 45 + 2 + x) * 3; o[i:i + 3] = bytes(c)
        open(sys.argv[2], 'wb').write(b'P6 %d %d 255\n' % (W, H) + bytes(o))
