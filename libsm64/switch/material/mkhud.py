"""Builds LayoutData/CounterLife{,Up,Kids}.szs for SM64-Odyssey (made from your own ROM and game dump; never commit the output).

Each of Odyssey's life gauge layouts gets SM64's power meter next to its own gauge: a hidden pane "Sm64" under
"All" (so the gauge's position, fades and cutscene hiding apply to it too) with the meter's two base halves and one
picture per health wedge count (Sm64Wedge1..8), textures decoded from the user's ROM. The mod shows "Sm64" and
hides "Life" in SM64 mode.
usage: mkhud.py <romfs>/LayoutData "Super Mario 64 (USA).z64" <out dir>
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from szs import yaz0, sarc
from mkmat2 import mio0, swizzle_offset

# ROM: segment 3 (MIO0) of the US version and the textures' offsets in it (sm64 decomp assets.json)
SEG3 = 2102288
METER = [  # texture name, offset, w, h
    ('Sm64MeterL^c', 144352, 32, 64),
    ('Sm64MeterR^c', 148448, 32, 64),
    ('Sm64Wedge1^c', 166880, 32, 32),
    ('Sm64Wedge2^c', 164832, 32, 32),
    ('Sm64Wedge3^c', 162784, 32, 32),
    ('Sm64Wedge4^c', 160736, 32, 32),
    ('Sm64Wedge5^c', 158688, 32, 32),
    ('Sm64Wedge6^c', 156640, 32, 32),
    ('Sm64Wedge7^c', 154592, 32, 32),
    ('Sm64Wedge8^c', 152544, 32, 32),
]
SCALE = 2.0   # N64 pixels to layout units: the meter (64x64) as big as Odyssey's gauge (128)

u16 = lambda b, o: struct.unpack_from('<H', b, o)[0]
u32 = lambda b, o: struct.unpack_from('<I', b, o)[0]
u64 = lambda b, o: struct.unpack_from('<Q', b, o)[0]

def block_height(rows):
    bh = 16
    while bh > 1 and rows <= (bh // 2) * 8:
        bh //= 2
    return bh

def rgba8_texture(seg, off, w, h):
    """RGBA16 (5551) to block-linear RGBA8: (BRTI fields, data)."""
    bh = block_height(h)
    wb = w * 4
    size = (wb + 63) // 64 * 64 * ((h + 8 * bh - 1) // (8 * bh) * 8 * bh)
    out = bytearray(size)
    for y in range(h):
        for x in range(w):
            p, = struct.unpack_from('>H', seg, off + 2 * (y * w + x))
            r, g, b, a = (p >> 11) & 31, (p >> 6) & 31, (p >> 1) & 31, p & 1
            o = swizzle_offset(x, y, wb, 4, bh)
            out[o:o + 4] = bytes([r * 255 // 31, g * 255 // 31, b * 255 // 31, 255 if a else 0])
    return w, h, bh, bytes(out)

# ---- BNTX

def bntx_read(b):
    """[(name, BRTI header (0xa0 bytes), data)], the string table's names in order, the file name."""
    n = u32(b, 0x24)
    arr = u64(b, 0x28)
    texs = []
    for k in range(n):
        o = u64(b, arr + 8 * k)
        name_ptr = u64(b, o + 0x60)
        name = b[name_ptr + 2:name_ptr + 2 + u16(b, name_ptr)].decode()
        data = u64(b, u64(b, o + 0x70))
        assert u16(b, o + 0x16) == 1, 'one mip level expected'
        texs.append((name, bytes(b[o:o + 0xa0]), bytes(b[data:data + u32(b, o + 0x50)])))
    st = u16(b, 0x16)
    count = u32(b, st + 0x10)
    p = st + 0x18
    names = []
    for _ in range(count):
        ln = u16(b, p)
        names.append(b[p + 2:p + 2 + ln].decode())
        p += 2 + ln + 1
        p += p & 1
    return texs, names

def dict_bit(key, n):
    i = n >> 3
    return (key[len(key) - 1 - i] >> (n & 7)) & 1 if i < len(key) else 0

def dict_build(keys):
    """Nintendo's ResDic: [(ref, left, right)] for the root and each key."""
    nodes = [[-1, 0, 0, b'']]
    for i, key in enumerate(keys, 1):
        key = key.encode()
        prev, cur = 0, nodes[0][1]
        while nodes[prev][0] < nodes[cur][0]:
            prev, cur = cur, (nodes[cur][2] if dict_bit(key, nodes[cur][0]) else nodes[cur][1])
        other = nodes[cur][3]
        ref = next(n for n in range(max(len(key), len(other)) * 8) if dict_bit(key, n) != dict_bit(other, n))
        prev, cur = 0, nodes[0][1]
        while nodes[prev][0] < nodes[cur][0] and nodes[cur][0] < ref:
            prev, cur = cur, (nodes[cur][2] if dict_bit(key, nodes[cur][0]) else nodes[cur][1])
        nodes.append([ref, cur, i, key] if dict_bit(key, ref) else [ref, i, cur, key])
        if prev == 0:
            nodes[0][1] = i
        elif dict_bit(key, nodes[prev][0]):
            nodes[prev][2] = i
        else:
            nodes[prev][1] = i
    return nodes

def bntx_build(template, texs, names, file_name='__Combined'):
    """texs: [(name, BRTI header, data)] in dictionary order; names: the string table's order (file name first)."""
    out = bytearray(template[:0x58]) + bytes(0x140)          # header, NX header, memory pool
    n = len(texs)
    relocs = [[], []]                                         # pointer offsets, by the section they point into
    def ptr(at, value, section=0):
        struct.pack_into('<Q', out, at, value)
        relocs[section].append(at)
    arr = len(out); out += bytes(8 * n)
    out += bytes(-len(out) % 8)
    st = len(out)
    out += b'_STR' + bytes(12) + struct.pack('<I', len(names)) + bytes(4)   # count, then the empty string
    empty = st + 0x14
    soff = {}
    for s in names:
        soff[s] = len(out)
        out += struct.pack('<H', len(s)) + s.encode() + b'\0'
        out += bytes(len(out) & 1)
    out += bytes(-len(out) % 8)
    dic = len(out)
    nodes = dict_build([t[0] for t in texs])
    out += b'_DIC' + struct.pack('<I', n)
    for k, (ref, left, right, _) in enumerate(nodes):
        at = len(out)
        out += struct.pack('<iHH', ref, left, right) + bytes(8)
        ptr(at + 8, empty if k == 0 else soff[texs[k - 1][0]])
    struct.pack_into('<II', out, st + 4, len(out) - st, len(out) - st)
    brtis = []
    for k, (name, hdr, data) in enumerate(texs):
        o = len(out)
        brtis.append(o)
        ptr(arr + 8 * k, o)
        out += hdr + bytes(0x200) + bytes(8)
        struct.pack_into('<II', out, o + 4, 0x2a8, 0x2a8)
        ptr(o + 0x60, soff[name]); ptr(o + 0x68, 0x20); ptr(o + 0x70, o + 0x2a0)
        struct.pack_into('<Q', out, o + 0x78, 0)
        ptr(o + 0x80, o + 0xa0); ptr(o + 0x88, o + 0x1a0)
        struct.pack_into('<QQ', out, o + 0x90, 0, 0)
    sec0 = len(out)
    brtd = (len(out) + 0x10 + 0xfff) // 0x1000 * 0x1000 - 0x10
    struct.pack_into('<II', out, brtis[-1] + 4, brtd - brtis[-1], brtd - brtis[-1])
    out += bytes(brtd - len(out))
    out += b'BRTD' + bytes(12)
    for k, (name, hdr, data) in enumerate(texs):
        out += bytes(-len(out) % 0x200)
        ptr(brtis[k] + 0x2a0, len(out), 1)
        out += data
    out += bytes(-len(out) % 0x1000)
    struct.pack_into('<I', out, brtd + 8, len(out) - brtd)
    # NX header and file header
    struct.pack_into('<I', out, 0x24, n)
    ptr(0x28, arr); ptr(0x30, brtd, 1); ptr(0x38, dic); ptr(0x40, 0x58)
    rlt = len(out)
    entries = [[], []]
    for s in (0, 1):
        locs = sorted(relocs[s])
        i = 0
        while i < len(locs):
            j = i
            while j + 1 < len(locs) and locs[j + 1] == locs[j] + 8 and j + 1 - i < 255:
                j += 1
            entries[s].append(struct.pack('<IHBB', locs[i], 1, j - i + 1, 0))
            i = j + 1
    out += b'_RLT' + struct.pack('<III', rlt, 2, 0)
    out += struct.pack('<QIIII', 0, 0, sec0, 0, len(entries[0]))
    out += struct.pack('<QIIII', 0, brtd, rlt - brtd, len(entries[0]), len(entries[1]))
    out += b''.join(entries[0] + entries[1])
    struct.pack_into('<I', out, 0x10, soff[file_name] + 2)
    struct.pack_into('<H', out, 0x16, st)
    struct.pack_into('<II', out, 0x18, rlt, len(out))
    return bytes(out), relocs

def rlt_pointers(b):
    """{section: sorted pointer offsets} of a BNTX's relocation table."""
    r = u32(b, 0x18)
    ns = u32(b, r + 8)
    out = {}
    eo = r + 0x10 + ns * 0x18
    for s in range(ns):
        _, off, size, first, cnt = struct.unpack_from('<QIIII', b, r + 0x10 + s * 0x18)
        locs = []
        for e in range(first, first + cnt):
            o, sc, oc, pc = struct.unpack_from('<IHBB', b, eo + 8 * e)
            for _ in range(sc):
                for _ in range(oc):
                    locs.append(o); o += 8
                o += 8 * pc
        out[s] = sorted(locs)
    return out

def new_brti(template_hdr, w, h, bh, size):
    hdr = bytearray(template_hdr)
    struct.pack_into('<I', hdr, 0x1c, 0x0b01)                 # R8G8B8A8_UNORM
    struct.pack_into('<III', hdr, 0x24, w, h, 1)
    struct.pack_into('<I', hdr, 0x34, bh.bit_length() - 1)
    struct.pack_into('<I', hdr, 0x50, size)
    hdr[0x58:0x5c] = bytes([2, 3, 4, 5])                      # channels: R G B A
    return bytes(hdr)

# ---- BFLYT

def flyt_sections(b):
    hsize, nsec = u16(b, 6), u16(b, 0x10)
    o = hsize; secs = []
    for _ in range(nsec):
        sz = u32(b, o + 4)
        secs.append(bytearray(b[o:o + sz])); o += sz
    return b[:hsize], secs

def pane_name(s):
    return s[0x0c:0x24].split(b'\0')[0].decode()

def set_pane(s, name, flags, trans, size, alpha=255):
    s[8] = flags; s[10] = alpha
    s[0x0c:0x24] = name.encode().ljust(24, b'\0')
    struct.pack_into('<10f', s, 0x2c, trans[0], trans[1], 0, 0, 0, 0, 1, 1, size[0], size[1])

def patch_flyt(b, tex_names):
    head, secs = flyt_sections(b)
    kinds = [bytes(s[:4]) for s in secs]
    txl = secs[kinds.index(b'txl1')]
    old = [txl[12 + u32(txl, 12 + 4 * k):txl.index(b'\0', 12 + u32(txl, 12 + 4 * k))].decode()
           for k in range(u16(txl, 8))]
    names = old + tex_names
    body = bytearray(); offs = []
    for s in names:
        offs.append(4 * len(names) + len(body)); body += s.encode() + b'\0'
    t = bytearray(b'txl1' + bytes(4) + struct.pack('<HH', len(names), 0)) + b''.join(struct.pack('<I', x) for x in offs) + body
    t += bytes(-len(t) % 4)
    struct.pack_into('<I', t, 4, len(t))
    secs[kinds.index(b'txl1')] = t
    # materials: copies of PicShTest's (one texture, black/white colours, identity transform), texture swapped
    mat = secs[kinds.index(b'mat1')]
    nm = u16(mat, 8)
    moffs = [u32(mat, 12 + 4 * k) for k in range(nm)]
    ends = moffs[1:] + [len(mat)]
    mats = [bytes(mat[moffs[k]:ends[k]]) for k in range(nm)]
    tmpl = next(m for m in mats if m[:28].split(b'\0')[0] == b'PicShTest')
    assert u32(tmpl, 28) == 0x15 and len(tmpl) == 84, 'unexpected PicShTest material'
    first_mat = nm
    for k, tn in enumerate(tex_names):
        m = bytearray(tmpl)
        m[0:28] = ('Sm64Mat%d' % k).encode().ljust(28, b'\0')
        m[36:40] = bytes([0, 0, 0, 0])                         # black: transparent black
        m[40:44] = bytes([255, 255, 255, 255])                 # white
        struct.pack_into('<HBB', m, 44, len(old) + k, 0, 0)    # texture, clamp, point filtering (SM64's)
        struct.pack_into('<5f', m, 48, 0, 0, 0, 1, 1)
        mats.append(bytes(m))
    data = bytearray(); offs = []
    for m in mats:
        offs.append(12 + 4 * len(mats) + len(data)); data += m
    m = bytearray(b'mat1' + bytes(4) + struct.pack('<HH', len(mats), 0)) + b''.join(struct.pack('<I', x) for x in offs) + data
    struct.pack_into('<I', m, 4, len(m))
    secs[kinds.index(b'mat1')] = m
    # panes
    names_at = {pane_name(s): i for i, s in enumerate(secs) if bytes(s[:4]) in (b'pan1', b'pic1', b'txt1')}
    life = names_at['Life']
    pic_t = secs[names_at['PicShTest']]
    x0 = struct.unpack_from('<f', pic_t, 0x2c)[0]
    assert bytes(secs[life + 1][:4]) == b'pas1'
    depth = 0; i = life + 1
    while True:
        k = bytes(secs[i][:4])
        depth += k == b'pas1'; depth -= k == b'pae1'
        if depth == 0: break
        i += 1
    null = bytearray(secs[life]); set_pane(null, 'Sm64', 0x02, (0, 0), (30, 40))
    new = [null, bytearray(b'pas1' + struct.pack('<I', 8))]
    s = SCALE
    for k, tn in enumerate(tex_names):
        p = bytearray(pic_t)
        pname = tn.split('^')[0]
        if pname == 'Sm64MeterL':
            set_pane(p, pname, 0x01, (x0 - 16 * s, 0), (32 * s, 64 * s))
        elif pname == 'Sm64MeterR':
            set_pane(p, pname, 0x01, (x0 + 16 * s, 0), (32 * s, 64 * s))
        else:
            set_pane(p, pname, 0x00, (x0, 0), (32 * s, 32 * s))
        p[0x54:0x64] = b'\xff' * 16
        struct.pack_into('<HBB', p, 0x64, first_mat + k, 1, 0)
        struct.pack_into('<8f', p, 0x68, 0, 0, 1, 0, 0, 1, 1, 1)
        new.append(p)
    new.append(bytearray(b'pae1' + struct.pack('<I', 8)))
    secs[i + 1:i + 1] = new
    out = bytearray(head) + b''.join(secs)
    struct.pack_into('<I', out, 0x0c, len(out))
    struct.pack_into('<H', out, 0x10, len(secs))
    return bytes(out)

# ---- SARC

def sarc_bytes(files, align=0x1000):
    def h(name):
        x = 0
        for ch in name.encode(): x = (x * 0x65 + ch) & 0xffffffff
        return x
    names = sorted(files, key=h)
    nt = bytearray(); noff = {}
    for n in names:
        noff[n] = len(nt); nt += n.encode() + b'\0'; nt += b'\0' * (-len(nt) % 4)
    doff = (0x14 + 0xc + 0x10 * len(names) + 8 + len(nt) + align - 1) // align * align
    data = bytearray(); nodes = b''
    for n in names:
        data += b'\0' * (-len(data) % align); st = len(data); data += files[n]
        nodes += struct.pack('<IIII', h(n), 0x01000000 | (noff[n] // 4), st, len(data))
    out = bytearray(b'SARC' + struct.pack('<HHIIHH', 0x14, 0xfeff, doff + len(data), doff, 0x100, 0))
    out += b'SFAT' + struct.pack('<HHI', 0xc, len(names), 0x65) + nodes + b'SFNT' + struct.pack('<HH', 8, 0) + nt
    out += b'\0' * (doff - len(out)) + data
    assert sarc(bytes(out)) == files
    return bytes(out)

def yaz0_store(d, align=0x2000):
    y = bytearray(b'Yaz0' + struct.pack('>II', len(d), align) + b'\0' * 4)
    for k in range(0, len(d), 8):
        y.append(0xff); y += d[k:k + 8]
    return bytes(y)

def main(layout_dir, rom_path, out_dir):
    rom = open(rom_path, 'rb').read()
    seg = mio0(rom[SEG3:])
    meter = [(name,) + rgba8_texture(seg, off, w, h) for name, off, w, h in METER]
    for lay in ('CounterLife', 'CounterLifeUp', 'CounterLifeKids'):
        d = open(os.path.join(layout_dir, lay + '.szs'), 'rb').read()
        files = sarc(yaz0(d))
        ly = sarc(files['layout.lyarc'])
        bn = ly['timg/__Combined.bntx']
        texs, names = bntx_read(bn)
        # the writer must give back the game's own file (all but the relocation table's grouping)
        same, rel = bntx_build(bn, texs, names)
        n = u32(bn, 0x18)
        assert same[:0x1c] + same[0x20:n] == bn[:0x1c] + bn[0x20:n], 'BNTX rebuild differs'   # but the file size
        assert {s: sorted(v) for s, v in enumerate(rel)} == rlt_pointers(bn), 'BNTX relocations differ'
        tmpl = texs[0][1]
        for name, w, h, bh, data in meter:
            texs.append((name, new_brti(tmpl, w, h, bh, len(data)), data))
        texs.sort(key=lambda t: t[0])
        new_bn, _ = bntx_build(bn, texs, names + [m[0] for m in meter])
        assert [t[0] for t in bntx_read(new_bn)[0]] == [t[0] for t in texs]
        ly['timg/__Combined.bntx'] = new_bn
        blyt = 'blyt/%s.bflyt' % lay
        ly[blyt] = patch_flyt(ly[blyt], [m[0] for m in meter])
        files['layout.lyarc'] = sarc_bytes(ly)
        dst = os.path.join(out_dir, lay + '.szs')
        open(dst, 'wb').write(yaz0_store(sarc_bytes(files)))
        print('wrote', dst)

if __name__ == '__main__':
    main(*sys.argv[1:4])
