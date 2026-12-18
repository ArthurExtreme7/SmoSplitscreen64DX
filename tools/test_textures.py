#!/usr/bin/env python3
"""test_textures.py: whether every model in characters/local finds its textures (a part that misses one is black in the game). Looks where
src/characters.cpp does: the folder itself, the character's others, the game's files in ../romfs."""
import glob, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from stage import yaz, sarc, byml
GAME, LOCAL = (os.path.join(HERE, p) for p in ('../../romfs/ObjectData', '../characters/local')); cache = {}
q = lambda d, o: struct.unpack_from('<Q', d, o)[0]
def text(d, o): n, = struct.unpack_from('<H', d, o); return d[o + 2:o + 2 + n].decode('latin1')
def load(path):
    """(the textures its materials use, the textures in it, the archive it gets others from)"""
    if path in cache: return cache[path]
    files = dict(sarc(yaz(open(path, 'rb').read()))); d = next((v for k, v in files.items() if k.endswith('.bfres')), b''); init = files.get('InitModel.byml', b'')
    used = set()
    for m in re.finditer(b'FMAT', d):
        for k in range(16):                             # the list ends where the shader's names begin
            name = text(d, q(d, q(d, m.start() + 0x38) + 8 * k)) if q(d, m.start() + 0x38) else 'al'
            if name.startswith('al'): break
            used.add(name)
    at = d.find(b'BNTX'); has = {text(d[at:], q(d[at:], m.start() + 0x60)) for m in re.finditer(b'BRTI', d[at:])} if at >= 0 else set()
    cache[path] = used, has, (byml(init) or {}).get('TextureArc') if len(init) > 16 else None; return cache[path]
def find(folder, name):
    own = f'{folder}/{name}.szs'
    if os.path.exists(own): return own
    game = f'{GAME}/{name}.szs'
    others = [p for p in glob.glob(glob.escape(os.path.dirname(folder)) + f'/*/{name}.szs') if not os.path.exists(game)]
    return others[0] if others else game if os.path.exists(game) else None
bad = num = 0
for folder in sorted(glob.glob(LOCAL + '/*/*/')):
    folder = folder.rstrip('/'); names = {os.path.basename(p)[:-4] for p in glob.glob(glob.escape(folder) + '/Mario*.szs')}
    names |= {n[:-4] + 'Cap' for n in names if n.endswith('Head') and find(folder, n[:-4] + 'Cap')}
    for name in sorted(names):
        path = find(folder, name); used, has, textures = load(path); source = textures and find(folder, textures); num += 1
        missing = used - has - (load(source)[1] if source else set())
        if missing: bad += 1; print(f"{os.path.relpath(folder, LOCAL)}: {name}{'' if path.startswith(folder) else ' (the game has it)'}: no {', '.join(sorted(missing))} in {textures}")
print(num, 'models,', bad, 'miss a texture'); sys.exit(bool(bad))
