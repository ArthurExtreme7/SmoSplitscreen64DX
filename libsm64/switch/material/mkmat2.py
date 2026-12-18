"""Builds ObjectData/SM64MarioVertexColor0.szs for SM64-Odyssey (made from your own ROM and game dump; never commit the output).

The material is the game's RailCollisionMaterial (alRenderMaterial: base colour = texture x vertex colour) with:
  - its albedo replaced by an 8x8 grid of 64x64 cells: SM64 Mario's textures (decoded from the user's ROM), each
    pre-blended over the colour SM64 draws it on (G_CC_BLENDRGBFADEA), and white cells for untextured triangles;
  - one mip level, its alpha mask opaque except the wing cap's wings (cutouts) and the vanish cap's checkered
    cells, and its normal map flat;
  - every name changed to SM64MarioVertexColor0 (same length as RailCollisionMaterial).
usage: mkmat2.py RailCollisionMaterial.szs "Super Mario 64 (USA).z64" SM64MarioVertexColor0.szs  (also writes 1 and 2)
"""
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from szs import yaz0, sarc
import bfres

OLD, NEW = 'RailCollisionMaterial', 'SM64MarioVertexColor0'
TEX_ROM_OFFSET = 1132368
TEX = [  # offset, w, h, background (SM64 light colour the texture is blended over)
    (144, 64, 32, (255, 255, 255)),     # 0 metal
    (4240, 32, 32, (255, 0, 0)),        # 1 yellow button (drawn with the red light)
    (6288, 32, 32, (255, 0, 0)),        # 2 M logo: SM64 draws it under the brown hair light, but around the
                                        #   emblem that only shows as a dark ring here: the cap's red instead
    (8336, 32, 32, (0xfe, 0xc1, 0x79)), # 3 sideburn (beige)
    (10384, 32, 32, (0xfe, 0xc1, 0x79)),# 4 mustache
    (12432, 32, 32, (0xfe, 0xc1, 0x79)),# 5 eyes front
    (14480, 32, 32, (0xfe, 0xc1, 0x79)),# 6 eyes half closed
    (16528, 32, 32, (0xfe, 0xc1, 0x79)),# 7 eyes closed
    (30864, 32, 32, (0xfe, 0xc1, 0x79)),# 8 eyes dead
    (32912, 32, 64, (255, 255, 255)),   # 9 wings 1
    (37008, 32, 64, (255, 255, 255)),   # 10 wings 2
]

def mio0(d):
    assert d[:4] == b'MIO0'
    size, comp, raw = struct.unpack('>III', d[4:16])
    out = bytearray(); bits = 16; bitn = 0; word = 0
    while len(out) < size:
        if bitn == 0:
            word, = struct.unpack('>I', d[bits:bits + 4]); bits += 4; bitn = 32
        bit = word >> 31; word = (word << 1) & 0xffffffff; bitn -= 1
        if bit:
            out.append(d[raw]); raw += 1
        else:
            v, = struct.unpack('>H', d[comp:comp + 2]); comp += 2
            n, off = (v >> 12) + 3, (v & 0xfff) + 1
            for _ in range(n):
                out.append(out[-off])
    return bytes(out)

def textures(rom):
    data = mio0(rom[TEX_ROM_OFFSET:])
    out = []
    for off, w, h, bg in TEX:
        img = []; mask = []
        for i in range(w * h):
            p, = struct.unpack('>H', data[off + 2 * i:off + 2 * i + 2])
            r, g, b, a = (p >> 11) & 31, (p >> 6) & 31, (p >> 1) & 31, p & 1
            r, g, b = r * 255 // 31, g * 255 // 31, b * 255 // 31
            img.append((r, g, b) if a else bg)
            mask.append(bool(a))
        out.append((w, h, img, mask))
    return out

# textures SM64 draws as cutouts (LAYER_ALPHA): their transparent texels go into the material's alpha mask
CUTOUT = {9, 10}    # the wing cap's wings

COLORS_H = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../src/mario64_colors.h')
EMBLEMS = 11        # the first of the 5 cells with the cap's emblem in each colour of the wardrobe, 4 to a cell

def mario64_colors():
    """the table in src/mario64_colors.h"""
    rows = re.findall(r'\{ "(\d\d)", u"([^"]+)", 0x([0-9a-f]{6}), "(\w+)" \}', open(COLORS_H).read())
    assert 0 < len(rows) <= 20
    return [{'id': i, 'name': n, 'rgb': tuple(bytes.fromhex(c)), 'picture': p} for i, n, c, p in rows]

def recolor(c, new, full=255):
    """what is red in c (full: the brightest red) in another colour; its white stays"""
    white = min(c); red = min(1, (max(c) - white) / full)
    return tuple(min(255, round(white * (1 - red) + v * red)) for v in new)

def emblems(img, w, h):
    """the M logo for each colour of the cap. On a white one the M stays red"""
    def is_red(x, y): c = img[y * w + x]; return c[0] - min(c) > 60
    around = set(); todo = [(x, y) for x in range(w) for y in range(h) if x in (0, w - 1) or y in (0, h - 1)]
    while todo:                                                     # the cap's red, from the edges inwards
        x, y = todo.pop()
        if (x, y) in around or not (0 <= x < w and 0 <= y < h) or not is_red(x, y): continue
        around.add((x, y)); todo += [(x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)]
    for color in mario64_colors():
        rgb = color['rgb']
        yield [c if min(rgb) > 200 and (i % w, i // w) not in around else recolor(c, rgb) for i, c in enumerate(img)]

def atlas(rom):
    """The albedo texels and the alpha mask (True: opaque)."""
    W = 512
    px = [(255, 255, 255)] * (W * W)
    opaque = [True] * (W * W)
    for i, (w, h, img, mask) in enumerate(textures(rom)):
        cx, cy = (i % 8) * 64, (i // 8) * 64
        for y in range(64):
            for x in range(64):     # outside the texture: its edge texel (SM64 clamps)
                src = min(y, h - 1) * w + min(x, w - 1)
                px[(cy + y) * W + cx + x] = img[src]
                if i in CUTOUT:
                    opaque[(cy + y) * W + cx + x] = mask[src]
    w, h, img, _ = textures(rom)[2]
    for k, colored in enumerate(emblems(img, w, h)):
        cx, cy = ((EMBLEMS + k // 4) % 8) * 64 + k % 2 * 32, ((EMBLEMS + k // 4) // 8) * 64 + k % 4 // 2 * 32
        for y in range(32):
            for x in range(32):
                px[(cy + y) * W + cx + x] = colored[y * w + x]
    # the vanish cap: SM64 draws Mario see-through; here a dithered cutout stands in for it.
    # Cells 16 + i: texture i again, checkered. VANISH_BLOCK: white, checkered, for the untextured triangles (the
    # mod maps them onto it by their position seen from the camera)
    # 2 x 2 texel squares, VANISH_OPAQUE of every 16 kept, spread by a 4 x 4 ordered dither (Bayer)
    bayer = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
    def checker(x, y):
        return bayer[(y >> 1) & 3][(x >> 1) & 3] < VANISH_OPAQUE
    for i in range(EMBLEMS + 5):
        cx, cy = (i % 8) * 64, (i // 8) * 64
        dx, dy = ((16 + i) % 8) * 64, ((16 + i) // 8) * 64
        for y in range(64):
            for x in range(64):
                px[(dy + y) * W + dx + x] = px[(cy + y) * W + cx + x]
                opaque[(dy + y) * W + dx + x] = opaque[(cy + y) * W + cx + x] and checker(x, y)
    bx, by, bs = VANISH_BLOCK
    for y in range(bs):
        for x in range(bs):
            opaque[(by + y) * W + bx + x] = checker(x, y)
    return px, opaque

VANISH_BLOCK = (384, 256, 128)   # x, y, size in texels: cells 38, 39, 46 and 47
VANISH_OPAQUE = 6                # of 16: the vanish cap is 62.5% see-through

def rgb565(c):
    return ((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)

def unpack565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)

def bc1_block(cols):
    lum = [c[0] * 3 + c[1] * 6 + c[2] for c in cols]
    hi, lo = cols[lum.index(max(lum))], cols[lum.index(min(lum))]
    c0, c1 = rgb565(hi), rgb565(lo)
    if c0 == c1:
        return struct.pack('<HHI', c0, c1, 0)
    if c0 < c1:
        c0, c1 = c1, c0
    a, b = unpack565(c0), unpack565(c1)
    pal = [a, b, tuple((2 * a[k] + b[k]) // 3 for k in range(3)), tuple((a[k] + 2 * b[k]) // 3 for k in range(3))]
    idx = 0
    for i, c in enumerate(cols):
        best = min(range(4), key=lambda j: sum((c[k] - pal[j][k]) ** 2 for k in range(3)))
        idx |= best << (2 * i)
    return struct.pack('<HHI', c0, c1, idx)

def swizzle_offset(x, y, width_bytes, bpp, block_height):
    """Tegra block-linear byte offset of element (x, y): GOBs of 64 bytes x 8 rows, block_height GOBs per block."""
    gobs_wide = (width_bytes + 63) // 64
    xb = x * bpp
    off = (y // (8 * block_height)) * 512 * block_height * gobs_wide
    off += (xb // 64) * 512 * block_height + ((y % (8 * block_height)) // 8) * 512
    off += ((xb % 64) // 32) * 256 + ((y % 8) // 2) * 64 + ((xb % 32) // 16) * 32 + (y % 2) * 16 + (xb % 16)
    return off

def encode_mask(opaque, block_height):
    """BC4: alpha0 = 255, alpha1 = 0, a 3-bit index per texel (0: opaque, 1: transparent)."""
    W = 512; bw = W // 4
    out = bytearray(bw * bw * 8)
    for by in range(bw):
        for bx in range(bw):
            bits = 0
            for j in range(4):
                for i in range(4):
                    if not opaque[(by * 4 + j) * W + bx * 4 + i]:
                        bits |= 1 << (3 * (j * 4 + i))
            o = swizzle_offset(bx, by, bw * 8, 8, block_height)
            out[o:o + 8] = bytes([255, 0]) + bits.to_bytes(6, 'little')
    return bytes(out)

def encode_albedo(px, block_height):
    W = 512; bw = W // 4
    out = bytearray(bw * bw * 8)
    for by in range(bw):
        for bx in range(bw):
            cols = [px[(by * 4 + j) * W + bx * 4 + i] for j in range(4) for i in range(4)]
            o = swizzle_offset(bx, by, bw * 8, 8, block_height)
            out[o:o + 8] = bc1_block(cols)
    return bytes(out)

# Lighting variants (the mod can switch between them in game):
#   0: the game's lighting (PBR, sun and shadows)
#   1: no sun: ambient light only
#   2: SM64's look: no sun, and the colour (texture x vertex colour, shaded by the mod like the N64 does) is emissive
VARIANTS = {
    0: {},
    1: {'is_no_dir_light': '1'},
    2: {'is_no_dir_light': '1', 'enable_emission': '1', 'o_emission': '80', 'emission_scale_type': '0'},
}

def set_options(bf, changes):
    """Shader option values point at shared strings: point each changed one at another option's string of that value."""
    i = bf.find(b'FMAT')
    sa = bfres.u64(bf, i + 0x28)
    nopt = bfres.u16(bf, sa + 0x46)
    keys = bfres.dic(bf, bfres.u64(bf, sa + 0x38))
    arr = bfres.u64(bf, sa + 0x30)
    ptrs = [bfres.u64(bf, arr + 8 * k) for k in range(nopt)]
    vals = [bfres.s(bf, p) for p in ptrs]
    for key, val in changes.items():
        k = keys.index(key)
        src = vals.index(val)
        struct.pack_into('<Q', bf, arr + 8 * k, ptrs[src])
        print(f'  {key}: {vals[k]} -> {val}')

def build(src, rom_path, dst, variant=0):
    d = open(src, 'rb').read(); files = sarc(yaz0(d) if d[:4] == b'Yaz0' else d)
    bf = bytearray(files[OLD + '.bfres'])
    rom = open(rom_path, 'rb').read()
    b = bf.find(b'BNTX'); i = b
    blocks = {0x1d: bytes.fromhex('ffff000000000000'), 0x1e: bytes.fromhex('8080000000000000') * 2}
    while True:
        i = bf.find(b'BRTI', i + 1)
        if i < 0: break
        fmt, = struct.unpack_from('<I', bf, i + 0x1c); size, = struct.unpack_from('<I', bf, i + 0x50)
        ptrs, = struct.unpack_from('<Q', bf, i + 0x70); data = b + struct.unpack_from('<Q', bf, b + ptrs)[0]
        if fmt >> 8 == 0x1d:
            bh = 1 << struct.unpack_from('<I', bf, i + 0x34)[0]
            msk = encode_mask(atlas(rom)[1], bh)
            bf[data:data + len(msk)] = msk
            struct.pack_into('<H', bf, i + 0x16, 1)
            print('alpha mask: wing and vanish cutouts, block height', bh)
        elif fmt >> 8 == 0x1a:
            bh = 1 << struct.unpack_from('<I', bf, i + 0x34)[0]
            alb = encode_albedo(atlas(rom)[0], bh)
            bf[data:data + len(alb)] = alb
            struct.pack_into('<H', bf, i + 0x16, 1)          # one mip level: the atlas has no mips
            print('albedo: SM64 textures, block height', bh)
        else:
            blk = blocks[fmt >> 8]; bf[data:data + size] = blk * (size // len(blk))
    set_options(bf, VARIANTS[variant])
    new = NEW[:-1] + str(variant)
    bf = bytes(bf).replace(OLD.encode(), new.encode())
    files[OLD + '.bfres'] = bf
    files = {k.replace(OLD, new): v for k, v in files.items()}
    write_szs(files, dst)

def write_szs(files, dst):
    def h(name):
        x = 0
        for ch in name.encode(): x = (x * 0x65 + ch) & 0xffffffff
        return x
    names = sorted(files, key=h)
    nt = bytearray(); noff = {}
    for n in names:
        noff[n] = len(nt); nt += n.encode() + b'\0'; nt += b'\0' * (-len(nt) % 4)
    ALIGN = 0x2000
    doff = (0x14 + 0xc + 0x10 * len(names) + 8 + len(nt) + ALIGN - 1) // ALIGN * ALIGN
    data = bytearray(); nodes = b''
    for n in names:
        data += b'\0' * (-len(data) % ALIGN); st = len(data); data += files[n]
        nodes += struct.pack('<IIII', h(n), 0x01000000 | (noff[n] // 4), st, len(data))
    out = bytearray(b'SARC' + struct.pack('<HHIIHH', 0x14, 0xfeff, doff + len(data), doff, 0x100, 0))
    out += b'SFAT' + struct.pack('<HHI', 0xc, len(names), 0x65) + nodes + b'SFNT' + struct.pack('<HH', 8, 0) + nt
    out += b'\0' * (doff - len(out)) + data
    y = bytearray(b'Yaz0' + struct.pack('>II', len(out), 0x1000) + b'\0' * 4)   # 0x1000: GPU data alignment
    for k in range(0, len(out), 8):
        y.append(0xff); y += out[k:k + 8]
    open(dst, 'wb').write(y)
    assert all(sarc(yaz0(bytes(y)))[k] == v for k, v in files.items())
    print('wrote', dst, len(y))

if __name__ == '__main__':
    # out: the path of variant 0 (…0.szs); the other variants go next to it with their number
    src, rom, out = sys.argv[1:4]
    for v in VARIANTS:
        print('variant', v)
        build(src, rom, out[:-len('0.szs')] + f'{v}.szs', v)
