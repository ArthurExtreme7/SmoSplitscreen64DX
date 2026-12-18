#!/usr/bin/env python3
"""deploy_romfs.py OUT [--no-models]: part of the build. Runs voices.py if it changed, and
makes OUT the same as characters/romfs, Mario 64's files (from libsm64/switch/material: mkmat2.py, mkhud.py) and, without
--no-models, the costume packs as they were downloaded, in Characters/_Packs, and what is in characters/local (src/characters.h)."""
import filecmp, os, pathlib, shutil, struct, subprocess, sys
H = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); out, options = sys.argv[1], sys.argv[2:]
packs, romfs = (os.path.join(H, p) for p in ('costumes stuff', 'characters/romfs'))
def files(d): return sorted(os.path.relpath(os.path.join(r, f), d) for r, _, fs in os.walk(d) for f in fs)
def update(what, script, sources, stamp, *args):
    """runs the script if one of its sources changed. Without the packs: what is in the repository is used as it is"""
    now = ''.join(f'{p}\t{s.st_size}\t{s.st_mtime_ns}\n' for p, s in ((os.path.relpath(p, H), os.stat(p)) for p in sources)); stamp = os.path.join(H, 'characters', stamp)
    if os.path.exists(stamp) and open(stamp).read() == now: return
    print(f'-- Packing {what}'); sys.stdout.flush()
    subprocess.run([sys.executable, '-I', os.path.join(H, script), *args], check=True); open(stamp, 'w').write(now)
if os.path.isdir(os.path.join(H, '../romfs')):
    tool = lambda *names: [os.path.join(H, 'tools', x) for x in names]
    update('what is Mario\'s voice', 'tools/voices.py', tool('voices.py'), 'voices_from.txt', os.path.join(romfs, 'SoundData/Voices.bin'))
want, n = {f: os.path.join(romfs, f) for f in files(romfs)}, 0
for folder, sub, names in (('ObjectData', '', [f'SM64MarioVertexColor{i}' for i in range(3)]), ('LayoutData', 'hud', ['CounterLife', 'CounterLifeUp', 'CounterLifeKids'])):
    for name in names:
        src = os.path.join(H, 'libsm64/switch/material', sub, name + '.szs')
        if os.path.exists(src): want[f'{folder}/{name}.szs'] = src
        else: print(f'-- WARNING: {src} is missing: Mario 64 does not work without it (see README.md)')
colors = os.path.join(H, 'characters/mario64')
for f in files(colors): want[f] = os.path.join(colors, f)
if not files(colors): print('-- WARNING: characters/mario64 is missing: Mario 64 has no colours without it (tools/mario64_colors.py)')
if '--no-models' not in options:                        # as they were downloaded
    used = {l.split('=', 1)[1].split(':')[0].strip() for i in pathlib.Path(romfs).glob('Characters/*/character.ini') for l in i.read_text().splitlines() if l.startswith('Pack =')}
    models = {f'Characters/_Packs/{pack.name}/{f.name}': str(f) for pack in sorted(pathlib.Path(packs).glob('*/*')) if pack.name in used for p in ('Mario*.szs', 'PlayerAnimation*.szs') for f in sorted(pack.rglob(p))}
    local = os.path.join(H, 'characters/local')         # whole character folders, not in the repository
    models |= {f'Characters/{f}': os.path.join(local, f) for f in files(local)}
    want.update(models)
    if not models: print('-- No models (characters/local): only Mario and Mario 64 until there are some in romfs/Characters')
else: want = {f: a for f, a in want.items() if not f.endswith('.wav')}      # no recordings either
for f in set(files(out)) - set(want): os.remove(os.path.join(out, f)); n += 1
for d, _, _ in os.walk(out, topdown=False):             # folders that are left empty
    if not os.listdir(d): os.rmdir(d)
for f, a in sorted(want.items()):
    b = os.path.join(out, f)
    if os.path.exists(b) and os.stat(a).st_mtime_ns == os.stat(b).st_mtime_ns and filecmp.cmp(a, b): continue
    os.makedirs(os.path.dirname(b), exist_ok=True); shutil.copy2(a, b); n += 1
print(f'-- Deploying romfs: {len(want)} files, {n} changed')
shutil.copy2(os.path.join(H, 'CREDITS.md'), os.path.join(os.path.dirname(os.path.abspath(out)), 'CREDITS.md'))
