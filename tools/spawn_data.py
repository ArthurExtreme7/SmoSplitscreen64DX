#!/usr/bin/env python3
"""spawn_data.py: writes src/spawn_data.inc, what the game's stage files would say about each enemy that src/spawn.cpp can make.
Each is one the game itself placed somewhere (romfs/StageData), without its links (switches and such) and without a hat. A Paragoomba keeps its rail: without
one it is gone at once."""
import glob, json, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage

# name, what the game calls the capture (SystemData/HackObjList), unit, class, what differs from the placed one, MB its files may need,
# how far beside the other one, how.
# Not here, so nobody gets one: what is part of the map or stays at its place (Chain Chomps, binoculars, the cactus and other things that
# only slide, forks, trees, boulders, poles, manholes, cars, Piranha Plants, zippers, wires...), and Bowser.
KINDS = [
    ('Frog', 'Frog', 'Frog', 'Frog', dict(IsWearingCap=False, IsMoon=False), 6, 300, 'Cappy'),
    ('Goomba', 'Kuribo', 'KuriboPossessed', 'KuriboPossessed', dict(RideOnNum=0, IsGold=False), 6, 300, 'Cappy'),
    ('Paragoomba', 'KuriboWing', 'KuriboWing', 'KuriboWing', dict(MoveType=0, CapName=None), 6, 300, 'Cappy'),
    ('T-Rex', 'TRex', 'TRex', 'TRexSleep', {}, 22, 1000, 'Cappy'),
    ('Bullet Bill', 'Killer', 'KillerLauncher', 'KillerLauncher', dict(IsNoCap=True, IsSuddenlyLaunchFirst=True, WaitFrame=60, DelayFrame=-1), 8, 700, 'Launcher'),
    ('Banzai Bill', 'KillerMagnum', 'KillerLauncherMagnum', 'KillerLauncher', dict(IsNoCap=True, IsSuddenlyLaunchFirst=True, WaitFrame=60, DelayFrame=-1), 8, 1000, 'Launcher'),
    ('Moe-Eye', 'Megane', 'Megane', 'Megane', {}, 8, 400, 'Cappy'),
    ('Glydon', 'Kakku', 'Kakku', 'Kakku', dict(IsUseOtherCamera=False), 8, 400, 'Cappy'),
    ('Lakitu', 'JugemFishing', 'JugemFishing', 'JugemFishing', dict(IsFreeze=False, IsValidMoveCamera=False), 8, 400, 'Cappy'),
    ('Cheep Cheep', 'Pukupuku', 'Pukupuku', 'Pukupuku', dict(MoveType=0), 7, 300, 'Cappy'),
    ('Snow Cheep Cheep', 'PukupukuSnow', 'PukupukuSnow', 'Pukupuku', dict(MoveType=0), 7, 300, 'Cappy'),
    ('Uproot', 'Senobi', 'Senobi', 'Senobi', dict(IsScalable=False, IsWearingCap=False), 7, 300, 'Cappy'),
    ('Fire Bro', 'FireBros', 'FireBrosPossessed', 'FireBrosPossessed', dict(BrosCapType='None', NoMoveFarPlayer=True), 8, 450, 'Cappy'),
    ('Hammer Bro', 'HammerBros', 'HammerBrosPossessed', 'HammerBrosPossessed', dict(BrosCapType='None', IsConnectToCollision=False), 8, 450, 'Cappy'),
    ('Sherm', 'Tank', 'Tank', 'Tank', dict(CapType='None', IsRevive=False), 12, 600, 'Cappy'),
    ('Coin Coffer', 'Gamane', 'Gamane', 'Gamane', {}, 8, 400, 'Cappy'),
    ('Tropical Wiggler', 'Imomu', 'Imomu', 'Imomu', dict(IsOnCap=False, CapName=None), 7, 400, 'Cappy'),
    ('Ty-foo', 'Byugo', 'Byugo', 'Byugo', {}, 7, 700, 'Cappy'),
    ('Shiverian Racer', 'Yukimaru', 'Yukimaru', 'Yukimaru', dict(IsHackStart=False), 10, 400, 'Cappy'),
    ('Gushen', 'Hosui', 'Hosui', 'Hosui', {}, 9, 400, 'Cappy'),
    ('Lava Bubble', 'Bubble', 'TestCaptureBubble', 'Bubble', dict(StageStartHack=False), 6, 200, 'Forced'),
    ('Pokio', 'Tsukkun', 'Tsukkun', 'Tsukkun', dict(CapName=None), 7, 300, 'Cappy'),
    ('Jizo', 'Statue', 'StatueJizo', 'Statue', {}, 6, 350, 'Cappy'),
    ('Parabones', 'KaronWing', 'KaronWing', 'KaronWing', dict(IsWearingCap=False), 8, 350, 'Cappy'),
    ("Chargin' Chuck", 'Bull', 'Bull', 'Bull', dict(IsUseSpecialCollisionCheck=False), 7, 450, 'Cappy'),
    ('Yoshi', 'Yoshi', 'Yoshi', 'Yoshi', dict(IsFukankunZoomCapMessage=False), 9, 350, 'Cappy'),
]
# these remember the place they were made at: a new one is made each time. The others come back
STAYS = 'KuriboWing', 'KillerLauncher'
KEEP_LINKS = { 'KuriboWing': ['Rail'] }
SKIP = ('SrcUnitLayerList', 'comment')
AXES = lambda v: dict(X=float(v), Y=float(v), Z=float(v))

FOLLOW = '制限付きフォロー'
def size(o, cameras):
    """the fewer the better"""
    return -len(cameras), len(o['Links']), len(str(o['Links']))
def placed():
    """(unit, class) -> a placement, with its cameras (CameraParam.byml of the same stage): the one with most of those, then fewest links"""
    best = {}
    for path in sorted(glob.glob(os.path.join(stage.ROMFS, '*Map.szs'))):
        files = list(stage.sarc(stage.yaz(open(path, 'rb').read())))
        tickets = {}
        for name, data in files:
            if name == 'CameraParam.byml':
                for t in (stage.byml(data) or {}).get('Tickets') or []:
                    # (not those that stay at a place of that stage)
                    if 'ObjId' in t['Id'] and 'Class' in t and not any(k.endswith('Pos') or k == 'CameraPos' for k in t.get('Param') or {}):
                        tickets.setdefault(t['Id']['ObjId'], []).append(t)
        for name, data in files:
            root = stage.byml(data) if data[:2] == b'YB' else None
            if not isinstance(root, list):
                continue
            for scenario in root:
                for objs in scenario.values() if isinstance(scenario, dict) else []:
                    for o in objs if isinstance(objs, list) else []:
                        if isinstance(o, dict) and 'UnitConfigName' in o and o.get('UnitConfig'):
                            key = o['UnitConfigName'], o['UnitConfig']['ParameterConfigName']
                            cameras = tickets.get(o['Id'], [])
                            if key not in best or size(o, cameras) < size(*best[key]):
                                best[key] = o, cameras
    return best

def pack(root):
    """BYML. Returns the data, and where each dictionary is"""
    keys, strings = set(), set()
    def collect(v):
        if isinstance(v, dict):
            keys.update(v); [collect(x) for x in v.values()]
        elif isinstance(v, list): [collect(x) for x in v]
        elif isinstance(v, str): strings.add(v)
    collect(root)
    keys, strings = (sorted(x, key=lambda s: s.encode()) for x in (keys, strings))
    out = bytearray(16)
    def table(names):
        while len(out) % 4: out.append(0)
        start = len(out); blob = bytearray(); at = 4 + 4 * (len(names) + 1); offsets = []
        for n in names: offsets.append(at + len(blob)); blob += n.encode() + b'\0'
        offsets.append(at + len(blob))
        out.extend(struct.pack('<I', 0xc2 | len(names) << 8) + struct.pack('<%dI' % len(offsets), *offsets) + blob)
        while len(out) % 4: out.append(0)
        return start
    where = {}
    def value(v):
        if v is None: return 0xff, 0
        if isinstance(v, bool): return 0xd0, int(v)
        if isinstance(v, int): return 0xd1, v & 0xffffffff
        if isinstance(v, float): return 0xd2, struct.unpack('<I', struct.pack('<f', v))[0]
        if isinstance(v, str): return 0xa0, strings.index(v)
        return (0xc1 if isinstance(v, dict) else 0xc0), node(v)
    def node(v):
        if isinstance(v, dict):
            items = [(keys.index(k), *value(v[k])) for k in sorted(v, key=lambda s: s.encode())]
            at = len(out); out.extend(struct.pack('<I', 0xc1 | len(items) << 8))
            for k, t, x in items: out.extend(struct.pack('<II', k | t << 24, x))
        else:
            items = [value(x) for x in v]
            at = len(out); out.extend(struct.pack('<I', 0xc0 | len(items) << 8) + bytes(t for t, _ in items))
            while len(out) % 4: out.append(0)
            for _, x in items: out.extend(struct.pack('<I', x))
        where[id(v)] = at
        return at
    k, s = table(keys), table(strings)
    r = node(root)
    struct.pack_into('<2sHIII', out, 0, b'YB', 3, k, s, r)
    return bytes(out), where

def positions(o):
    """all of them in this placement: its own first, then its rail's"""
    yield o['Translate']
    for k, v in o.items():
        for x in (v if isinstance(v, list) else [v]):
            if k == 'ControlPoints': yield x
            elif k not in ('UnitConfig', 'Translate', 'Rotate', 'Scale') and isinstance(x, dict):
                if 'Translate' in x: yield from positions(x)
                else: yield from (p for y in x.values() for z in (y if isinstance(y, list) else [y]) if isinstance(z, dict) for p in positions(z))

def main():
    best, root, cameras = placed(), [], []
    for i, (name, _, unit, cls, changes, mb, away, how) in enumerate(KINDS):
        key = unit, cls
        source, its = best.get(key, (None, []))
        if source is None:                                  # (nobody places an Uproot: it grows out of a point)
            print(f'{name}: not placed anywhere, made up')
            source = dict(ModelName=None, UnitConfigName=unit, IsLinkDest=False, LayerConfigName='Common', PlacementFileName='',
                UnitConfig=dict(DisplayName=unit, DisplayRotate=AXES(0), DisplayScale=AXES(1), DisplayTranslate=AXES(0),
                GenerateCategory='ObjectList', ParameterConfigName=cls, PlacementTargetFile='Map'))
        unknown = [k for k in changes if k not in source and key in best]
        if unknown: print(f'{name}: the placed one has no {unknown}')
        o = {k: v for k, v in source.items() if k not in SKIP}
        o.update(changes, Id=f'spawn{i}', Scale=AXES(1), Rotate=AXES(0),
            Links={k: v for k, v in source.get('Links', {}).items() if k in KEEP_LINKS.get(cls, [])})
        o.setdefault('Translate', AXES(0))
        o = json.loads(json.dumps(o))                       # (nothing shared between them)
        home = dict(o['Translate'])
        for p in positions(o):
            for axis in 'XYZ': p[axis] = float(p[axis] - home[axis])
        root.append(o)
        for t in json.loads(json.dumps(its)):
            suffix = t['Id'].get('Suffix')
            if (i, suffix) not in [c[:2] for c in cameras]: cameras.append((i, suffix, t))
        print(f'{name}: cameras', [(t['Id'].get('Suffix'), t['Class']['Name']) for t in its])
    kinds, root = root, root + [c[2] for c in cameras]
    data, where = pack(root)
    vector = lambda v: where[id(v)] + 8                     # its X's value; Y's and Z's are 8 bytes on each
    # read back what was written
    again = stage.byml(data)
    same = lambda a, b: abs(a - b) < 0.02 if isinstance(a, float) else a.keys() == b.keys() and all(same(a[k], b[k]) for k in a) if isinstance(a, dict) else len(a) == len(b) and all(map(same, a, b)) if isinstance(a, list) else a == b
    assert len(again) == len(root) and all(same(a, b) for a, b in zip(root, again))
    with open(os.path.join(HERE, '../src/spawn_data.inc'), 'w') as f:
        f.write('// Made by tools/spawn_data.py\n')
        f.write('const char* const spawn::cNames[] = {\n' + ''.join(f'    "{k[0]}",\n' for k in KINDS) + '};\n')
        f.write('// the capture; where its placement is in the data, and the X of its rotation; its first position and how many; MB; how far away; whether it can come back; how it is captured\n')
        f.write('static const Kind cKinds[] = {\n')
        moved = []
        for k, o in zip(KINDS, kinds):
            mine = list(positions(o))
            f.write(f"    {{ \"{k[1]}\", {where[id(o)]}, {vector(o['Rotate'])}, {len(moved)}, {len(mine)}, {k[5]}, {k[6]}, {'false' if k[3] in STAYS else 'true'}, Kind::{k[7]} }},\n")
            moved += mine
        f.write('};\n// where the X of each position is, and the position from the enemy\nstatic const Position cPositions[] = {\n')
        for p in moved: f.write(f"    {{ {vector(p)}, {{ {p['X']:.1f}f, {p['Y']:.1f}f, {p['Z']:.1f}f }} }},\n")
        f.write('};\n// kind, name (nullptr: without), where its settings are: from the stage the enemy is in\nstatic const Camera cCameras[] = {\n')
        for i, suffix, t in cameras: f.write('    { %d, %s, %d },\n' % (i, f'"{suffix}"' if suffix else 'nullptr', where[id(t)]))
        f.write('};\nstatic const char cFollowCamera[] = "' + FOLLOW + '";\n')
        f.write('// BYML\nalignas(8) static u8 sPlacements[] = {\n')
        for i in range(0, len(data), 32): f.write('    ' + ','.join(map(str, data[i:i + 32])) + ',\n')
        f.write('};\n')
    print(len(KINDS), 'kinds,', len(data), 'bytes')
main()
