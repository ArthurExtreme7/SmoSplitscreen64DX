import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from szs import yaz0, sarc
src, dst, old, new = sys.argv[1:5]
d = open(src, 'rb').read(); files = sarc(yaz0(d) if d[:4] == b'Yaz0' else d)
bf = bytearray(files[old + '.bfres'])
b = bf.find(b'BNTX'); i = b
blocks = {0x1a: bytes.fromhex('ffffffff00000000'), 0x1d: bytes.fromhex('ffff000000000000'),
          0x1e: bytes.fromhex('8080000000000000') * 2}
while True:
    i = bf.find(b'BRTI', i + 1)
    if i < 0: break
    fmt, = struct.unpack_from('<I', bf, i + 0x1c); size, = struct.unpack_from('<I', bf, i + 0x50)
    ptrs, = struct.unpack_from('<Q', bf, i + 0x70); data = b + struct.unpack_from('<Q', bf, b + ptrs)[0]
    blk = blocks[fmt >> 8]; bf[data:data + size] = blk * (size // len(blk))
    print('filled', hex(fmt), hex(size))
assert len(old) == len(new)
bf = bytearray(bytes(bf).replace(old.encode(), new.encode()))
files[old + '.bfres'] = bytes(bf)
files = {k.replace(old, new): v for k, v in files.items()}
def h(name):
    x = 0
    for ch in name.encode(): x = (x * 0x65 + ch) & 0xffffffff
    return x
names = sorted(files, key=h)
nt = bytearray(); noff = {}
for n in names:
    noff[n] = len(nt); nt += n.encode() + b'\0'
    nt += b'\0' * (-len(nt) % 4)
hdr = 0x14 + 0xc + 0x10 * len(names) + 8 + len(nt)
ALIGN = 0x2000
doff = (hdr + ALIGN - 1) // ALIGN * ALIGN
data = bytearray(); nodes = b''
for n in names:
    data += b'\0' * (-len(data) % ALIGN); st = len(data); data += files[n]
    nodes += struct.pack('<IIII', h(n), 0x01000000 | (noff[n] // 4), st, len(data))
out = bytearray(b'SARC' + struct.pack('<HHIIHH', 0x14, 0xfeff, doff + len(data), doff, 0x100, 0))
out += b'SFAT' + struct.pack('<HHI', 0xc, len(names), 0x65) + nodes + b'SFNT' + struct.pack('<HH', 8, 0) + nt
out += b'\0' * (doff - len(out)) + data
y = bytearray(b'Yaz0' + struct.pack('>II', len(out), 0x1000) + b'\0' * 4)
for k in range(0, len(out), 8):
    y.append(0xff); y += out[k:k + 8]
open(dst, 'wb').write(y)
chk = sarc(yaz0(bytes(y))); print(sorted(chk), len(y))
assert chk[new + '.bfres'] == files[new + '.bfres']
