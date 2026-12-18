#!/usr/bin/env python3
"""test_character_patch.py PACKS: src/character_patch.h on every costume archive of the packs in PACKS: only names change, and each
list still says the same."""
import glob, os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from stage import yaz, sarc, byml
MAIN = r'''
#include "character_patch.h"
#include <cstdio>
#include <cstdlib>
static int sNum; static char** sNames;
static char find(void*, const char* name) { for (int i = 0; i < sNum; i++) if (!strcmp(sNames[i], name)) return sNames[-1][0]; return 0; }
int main(int argc, char** argv) {   // FROM TO LETTER NAMES... or only SIZE: unpack
    if (argc == 2) {
        static unsigned char chunk[4096]; unsigned size = atoi(argv[1]); auto* out = (unsigned char*)malloc(size); fread(chunk, 1, 16, stdin);
        if (!character_patch::unpack(chunk, sizeof(chunk), [](unsigned char* to, unsigned room) { return (unsigned)fread(to, 1, room < 777 ? room : 777, stdin); }, out, size)) return 1;
        fwrite(out, 1, size, stdout); return 0; }
    static uint8_t d[64 << 20]; size_t n = fread(d, 1, sizeof(d), stdin); sNum = argc - 4; sNames = argv + 4;
    if (!character_patch::rename(d, n, argv[1], argv[2], find, nullptr)) return 1;
    fwrite(d, 1, n, stdout); }'''
def is_valid(d):   # alByamlLocalUtil::verifiByamlStringTable: otherwise the game takes the list for empty
    for table in struct.unpack_from('<II', d, 4):
        if not table: continue
        num = struct.unpack_from('<I', d, table)[0] >> 8; at = struct.unpack_from(f'<{num + 1}I', d, table + 4); s = [d[table + a:d.index(b'\0', table + a)] for a in at[:-1]]
        if at[0] != num * 4 + 8 or any(a >= b for a, b in zip(at, at[1:])) or any(d[table + a - 1] for a in at[1:]) or s != sorted(s): return False
    return True
def change(x, f): return {k: change(v, f) for k, v in x.items()} if isinstance(x, dict) else [change(v, f) for v in x] if isinstance(x, list) else f(x) if isinstance(x, str) else x
with tempfile.TemporaryDirectory() as tmp:
    exe = tmp + '/patch'; subprocess.run(['g++', '-std=c++20', '-O1', '-fsanitize=undefined', '-fsanitize-undefined-trap-on-error', '-I', HERE + '/../src', '-x', 'c++', '-', '-o', exe], input=MAIN.encode(), check=True); n, bad = 0, []
    for d in sorted({os.path.dirname(f) for f in glob.glob(glob.escape(sys.argv[1]) + '/**/Mario*.szs', recursive=True)}):
        names = {os.path.basename(f)[:-4] for f in glob.glob(glob.escape(d) + '/Mario*.szs')}
        for name in sorted(names):
            raw = open(f'{d}/{name}.szs', 'rb').read()
            if raw[:4] == b'Yaz0':
                z = subprocess.run([exe, str(struct.unpack_from('>I', raw, 4)[0])], input=raw, stdout=subprocess.PIPE)
                try: whole = yaz(raw); assert z.returncode == 0 and z.stdout == whole, name
                except IndexError: assert z.returncode == 1, name
            try: a = yaz(raw) if raw[:4] == b'Yaz0' else raw
            except IndexError: print('damaged:', f'{d}/{name}.szs'); continue
            to = 'MariZ' + name[5:]; new = lambda t: 'MariZ' + t[5:] if t in names else t
            b = subprocess.run([exe, name, to, 'Z', *names], input=a, stdout=subprocess.PIPE, check=True).stdout; assert len(a) == len(b)
            x, y = dict(sarc(a)), dict(sarc(b)); assert {k if k != name + '.bfres' else to + '.bfres' for k in x} == set(y), name
            mul, = struct.unpack_from('<I', b, 0x1c); hashes = []
            for i, k in enumerate(k for k, _ in sarc(b)):
                h = 0
                for c in k.encode(): h = (h * mul + (c - 256 if c > 127 else c)) & 0xffffffff
                assert h == struct.unpack_from('<I', b, 0x20 + i * 16)[0], k
                hashes.append(h)
            assert hashes == sorted(hashes)
            for k, v in x.items():
                w = y[to + '.bfres' if k == name + '.bfres' else k]
                if k in ('InitModel.byml', 'InitSubActor.byml') and len(v) > 16: assert change(byml(v), new) == byml(w), (name, k); bad += [f'{d}/{name}'] if is_valid(v) and not is_valid(w) else []
                else: assert v == w, (name, k)
            n += 1
    print(len(bad), 'that the game would not read:', *(os.path.basename(b) for b in bad)); assert not bad
    print(n, 'archives are right')
