#!/usr/bin/env python3
"""mario64_colors.py: Mario 64's wardrobe. From the game's Mario64 costume (../romfs) it makes one costume for each colour of
src/mario64_colors.h, into characters/mario64/ObjectData, which the build installs: Mari4NN (overalls), Mari4NNHead and
Mari4NNCap (cap), and Mari4Pictures with their pictures. Needs Pillow and texture2ddecoder (pip), for the game's pictures.

The sleeves belong to the body but have the hat's colour, so the mod paints them when it knows the hat: their texture blocks are
marked by their indices, MARK or MARK_2D (src/wardrobe.cpp, tintSleeves)."""
import os, re, struct, subprocess, sys, tempfile
import texture2ddecoder
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path += [HERE, os.path.join(HERE, '../libsm64/switch/material')]
from stage import yaz, sarc, byml
from mkmat2 import swizzle_offset, unpack565, rgb565, recolor, mario64_colors
GAME = os.path.join(HERE, '../../romfs/ObjectData'); OUT = os.path.join(HERE, '../characters/mario64/ObjectData')
MARK, MARK_2D = 0x12121212, 0x21212121
OLD = 'Mario64'

def textures(b):
    """name, offset of its BRTI, format, width, height, offset of its data, size, log2 of the block height: of each texture in a bfres"""
    base = b.find(b'BNTX\0\0\0\0'); assert base >= 0
    n, = struct.unpack_from('<I', b, base + 0x24); arr, = struct.unpack_from('<Q', b, base + 0x28)
    for i in range(n):
        t = base + struct.unpack_from('<Q', b, base + arr + 8 * i)[0]; assert b[t:t + 4] == b'BRTI'
        fmt, _, w, h, _, _, lay = struct.unpack_from('<7I', b, t + 0x1c); size, = struct.unpack_from('<I', b, t + 0x50)
        nm, = struct.unpack_from('<Q', b, t + 0x60); ptrs, = struct.unpack_from('<Q', b, t + 0x70); ln, = struct.unpack_from('<H', b, base + nm)
        yield bytes(b[base + nm + 2:base + nm + 2 + ln]).decode(), t, fmt, w, h, base + struct.unpack_from('<Q', b, base + ptrs)[0], size, lay
def texture(b, name): return next(t for t in textures(b) if t[0] == name)

def dim(c):             # SM64's full colours as the game's costume has them: red is 153, the white of the emblem 205
    return tuple(round(v * (0.6 + 0.2 * min(c) / 255)) for v in c)
def is_red(c): return c[0] > 100 and c[0] > 3 * max(c[1], c[2])
def is_blue(c): return c[2] > 40 and c[2] > 1.7 * max(c[0], c[1]) or c[2] > 150 and c[0] < 10    # the second: the 8-bit one's
def map_blocks(b, at, size, change, mark=None):
    """every BC1 block of a texture, its smaller versions too: the new colours of its two end points"""
    for o in range(at, at + size, 8):
        c0, c1, ix = struct.unpack_from('<HHI', b, o)
        if not c0 and not c1 and not ix: continue
        used = {ix >> 2 * i & 3 for i in range(16)}; old = [unpack565(c0), unpack565(c1)]
        if used == {0}: old[1] = old[0]
        if used == {1}: old[0] = old[1]
        if mark and all(map(is_red, old)):
            struct.pack_into('<HHI', b, o, *[rgb565(old[0])] * 2, mark); continue
        a, c = (rgb565(change(x)) for x in old)
        if a == c: ix = 0
        elif (a > c) != (c0 > c1):                      # the order of the two says how the block is read
            a, c = c, a; ix ^= 0x55555555 if c0 > c1 else sum((1 if ix >> 2 * i & 3 < 2 else 0) << 2 * i for i in range(16))
        struct.pack_into('<HHI', b, o, a, c, ix)

def rename_strings(d, change):
    """strings of the same length in a BYML whose order stays as it is"""
    o, = struct.unpack_from('<I', d, 8); n = struct.unpack_from('<I', d, o)[0] >> 8; before = after = []
    for i in range(n):
        p = o + struct.unpack_from('<I', d, o + 4 + 4 * i)[0]; s = bytes(d[p:d.index(0, p)]).decode(); t = change(s)
        before, after = before + [s], after + [t]; assert len(t.encode()) == len(s.encode()); d[p:p + len(t.encode())] = t.encode()
    assert sorted(after) == after, after

def convert(src, dst, edit):
    """archive src as dst. edit(files): changes what is in the files (name -> bytearray), not their size"""
    raw = open(f'{GAME}/{src}.szs', 'rb').read(); align, = struct.unpack_from('>I', raw, 8); d = bytearray(yaz(raw))
    data, = struct.unpack_from('<I', d, 12); n, mul = struct.unpack_from('<HI', d, 0x1a); names = 0x20 + n * 16 + 8; nodes = []; files = {}; place = {}
    for i in range(n):
        _, a, b, e = struct.unpack_from('<IIII', d, 0x20 + i * 16); s = names + (a & 0xffffff) * 4; old = d[s:d.index(0, s)].decode()
        name = dst + '.bfres' if old == src + '.bfres' else old
        assert len(name) <= len(old); d[s:s + len(old)] = name.encode().ljust(len(old), b'\0')
        files[name] = bytearray(d[data + b:data + e]); place[name] = data + b; h = 0
        for c in name.encode(): h = (h * mul + c) & 0xffffffff
        nodes.append((h, a, b, e))
    edit(files)
    for name, at in place.items():
        old = next(e - b for _, _, b, e in nodes if data + b == at); assert len(files[name]) <= old; d[at:at + old] = files[name].ljust(old, b'\0')
    for i, x in enumerate(sorted(nodes)): struct.pack_into('<IIII', d, 0x20 + i * 16, *x)
    assert files.keys() == dict(sarc(bytes(d))).keys()
    open(f'{OUT}/{dst}.szs', 'wb').write(subprocess.run([yaz0, str(align)], input=bytes(d), stdout=subprocess.PIPE, check=True).stdout)
    made.add(dst)

def emblem_pixels(im):
    """the M within the white of the emblem, as a set of pixels: the red that is not joined to the cap's"""
    red = im.convert('RGB'); px = red.load(); w, h = im.size
    mask = Image.new('L', im.size); m = mask.load()
    for y in range(h):
        for x in range(w): m[x, y] = 255 if px[x, y][0] > 60 and px[x, y][1] < px[x, y][0] * 0.45 else 0
    best = []; seen = 0
    for y in range(h):
        for x in range(w):
            if m[x, y] == 255:
                seen += 1; ImageDraw.floodfill(mask, (x, y), 100 + seen % 100); part = [(i, j) for j in range(h) for i in range(w) if m[i, j] == 100 + seen % 100]
                for p in part: m[p] = 1
                best.append(part)
    best.sort(key=len); return set().union(*(p for p in best[:-1]))     # the biggest is the cap

def bc3_block(p):
    """16 RGBA pixels"""
    alpha = [c[3] for c in p]; hi, lo = max(alpha), min(alpha); bits = 0
    if hi > lo:
        ramp = [hi, lo] + [((7 - i) * hi + i * lo) // 7 for i in range(1, 7)]
        for i, v in enumerate(alpha): bits |= min(range(8), key=lambda k: abs(ramp[k] - v)) << 3 * i
    seen = [c[:3] for c in p if c[3] > 8] or [(0, 0, 0)]
    far = max(((a, b) for a in seen for b in seen), key=lambda t: sum((x - y) ** 2 for x, y in zip(*t)))
    c0, c1 = sorted((rgb565(far[0]), rgb565(far[1])), reverse=True); a, b = unpack565(c0), unpack565(c1)
    ramp = [a, b, [(2 * x + y) / 3 for x, y in zip(a, b)], [(x + 2 * y) / 3 for x, y in zip(a, b)]]; ix = 0
    if c0 != c1:
        for i, c in enumerate(p): ix |= min(range(4), key=lambda k: sum((x - y) ** 2 for x, y in zip(ramp[k], c))) << 2 * i
    return struct.pack('<BB', hi, lo) + bits.to_bytes(6, 'little') + struct.pack('<HHI', c0, c1, ix)

def pictures(files):
    b = files['Mari4Pictures.bfres']
    def decode(name):
        _, _, fmt, w, h, at, _, lay = texture(b, name); assert fmt == 0x2d06 and w == h == 256                  # ASTC 4x4, sRGB
        rows = b''.join(bytes(b[(p := at + swizzle_offset(x, y, 1024, 16, 1 << lay)):p + 16]) for y in range(64) for x in range(64))
        return Image.frombytes('RGBA', (256, 256), texture2ddecoder.decode_astc(rows, 256, 256, 4, 4), 'raw', 'BGRA')
    suit, cap = decode(OLD), decode(OLD + 'Cap'); m = emblem_pixels(cap)
    def paint(im, rgb, is_suit):
        out = im.copy(); px = out.load(); shade = tuple(v * (0.88 if min(rgb) > 200 else 1) for v in rgb)
        for y in range(256):
            for x in range(256):
                r, g, bl, a = px[x, y]
                if not a: continue
                if is_suit:                             # overalls: blue of any brightness
                    s = bl - max(r, g)
                    if s > 30: px[x, y] = (*(min(255, round(min(r, g) * .5 + v * (s + min(r, g) * .5) / 200)) for v in shade), a)
                elif (x, y) in m and min(rgb) > 200: pass
                elif r - max(g, bl) > 12: px[x, y] = (*(min(255, round(min(g, bl) + (r - min(g, bl)) / 235 * max(0, v - min(g, bl) * (v / 255)))) for v in shade), a)
        return out
    for color in COLORS:
        for im, name in ((paint(suit, color['rgb'], True), color['picture']), (paint(cap, color['rgb'], False), color['picture'] + 'Cap')):
            _, brti, fmt, w, h, at, _, lay = texture(b, name); assert fmt == 0x2d06 and w == h == 256; px = im.load()
            struct.pack_into('<I', b, brti + 0x1c, 0x1c06)                                                   # BC3, sRGB
            for y in range(64):
                for x in range(64): o = at + swizzle_offset(x, y, 1024, 16, 1 << lay); b[o:o + 16] = bc3_block([px[4 * x + i, 4 * y + j] for j in range(4) for i in range(4)])
            if '--show' in sys.argv: im.save(os.path.join(tempfile.gettempdir(), f'mario64_{name}.png'))

if __name__ == '__main__':
    COLORS = mario64_colors(); os.makedirs(OUT, exist_ok=True); made = set()
    with tempfile.TemporaryDirectory() as tmp:
        yaz0 = tmp + '/yaz0'; subprocess.run(['gcc', '-O2', '-o', yaz0, HERE + '/yaz0.c'], check=True)
        for color in COLORS:
            new = 'Mari4' + color['id']; rgb = color['rgb']
            def body(files):
                b = files[new + '.bfres']; _, _, fmt, _, _, at, size, _ = texture(b, OLD + 'Body_alb'); assert fmt == 0x1a06
                map_blocks(b, at, size, lambda c: dim(rgb) if is_blue(c) else c, MARK)
            def body2D(files):
                b = files[new + '2D.bfres']; _, _, fmt, _, _, at, size, _ = texture(b, OLD + '2D'); assert fmt == 0x1a06
                map_blocks(b, at, size, lambda c: rgb if is_blue(c) else c, MARK_2D)
            def head_texture(files):
                b = files[new + 'HeadTexture.bfres']; _, _, fmt, w, h, at, size, lay = texture(b, OLD + 'Cap_alb'); assert fmt == 0x1a06 and w == h == 32
                inside = {at + swizzle_offset(x, y, 64, 8, 1 << lay) for y in range(2, 6) for x in range(2, 6)} if min(rgb) > 200 else set()
                keep = {o: bytes(b[o:o + 8]) for o in inside}                                                # a white cap keeps its red M
                map_blocks(b, at, size, lambda c: recolor(c, dim(rgb), 153) if c[0] - min(c) > 30 and c[0] > 100 else c)
                for o, was in keep.items(): b[o:o + 8] = was
            def head(files):
                files['InitPartsFixInfo.byml'][:] = files['InitPartsFixInfoMario64.byml']                    # how it sits on his own head
                rename_strings(files['InitModel.byml'], lambda s: s.replace(OLD + 'HeadTexture', new + 'HeadTexture'))
            def cap(files): rename_strings(files['InitModel.byml'], lambda s: s.replace(OLD + 'HeadTexture', new + 'HeadTexture'))
            for part, edit in (('', body), ('2D', body2D), ('HeadTexture', head_texture), ('Head', head), ('Cap', cap)): convert(OLD + part, new + part, edit)
        convert('TextureClothes', 'Mari4Pictures', pictures)
    for f in os.listdir(OUT):
        if f[:-4] not in made: os.remove(os.path.join(OUT, f))
    print(len(made), 'archives,', sum(os.path.getsize(f'{OUT}/{f}') for f in os.listdir(OUT)) >> 10, 'KB')
