#!/usr/bin/env python3
"""stage.py STAGE [REGEX] [SCENARIO]: the objects of a stage (unit or class name matching REGEX) with their position, links and arguments"""
import os, re, struct, sys
ROMFS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../romfs/StageData/')
def yaz(d):
    n = struct.unpack('>I', d[4:8])[0]; o = bytearray(); p = 16
    while len(o) < n:
        c = d[p]; p += 1
        for b in range(8):
            if len(o) >= n: break
            if c & (0x80 >> b): o.append(d[p]); p += 1; continue
            x = d[p] << 8 | d[p + 1]; p += 2; k = x >> 12
            if k: k += 2
            else: k = d[p] + 0x12; p += 1
            s = len(o) - (x & 0xfff) - 1
            for i in range(k): o.append(o[s + i])
    return bytes(o)
def sarc(d):
    data = struct.unpack('<I', d[12:16])[0]; n = struct.unpack('<H', d[0x1a:0x1c])[0]; names = 0x20 + n * 16 + 8
    for i in range(n):
        _, a, b, e = struct.unpack('<IIII', d[0x20 + i * 16:0x30 + i * 16]); s = names + (a & 0xffffff) * 4
        yield d[s:d.index(0, s)].decode(), d[data + b:data + e]
def byml(d):
    u = lambda p: struct.unpack('<I', d[p:p + 4])[0]
    u3 = lambda p: int.from_bytes(d[p:p + 3], 'little')
    def strs(o): return [d[o + u(o + 4 + i * 4):].split(b'\0', 1)[0].decode('utf8', 'replace') for i in range(u3(o + 1))] if o else []
    K, S = strs(u(4)), strs(u(8)); memo = {}
    def val(t, p):
        if t == 0xa0: return S[u(p)]
        if t in (0xc0, 0xc1): return node(u(p))
        if t == 0xd0: return bool(u(p))
        if t == 0xd1: return struct.unpack('<i', d[p:p + 4])[0]
        if t == 0xd2: return round(struct.unpack('<f', d[p:p + 4])[0], 2)
        return None if t == 0xff else u(p)
    def node(o):
        if o in memo: return memo[o]
        n = u3(o + 1)
        if d[o] == 0xc1:
            r = memo[o] = {}
            for i in range(n): e = o + 4 + i * 8; r[K[u3(e)]] = val(d[e + 3], e + 4)
        else:
            r = memo[o] = []; v = o + 4 + (n + 3) // 4 * 4
            for i in range(n): r.append(val(d[o + 4 + i], v + i * 4))
        return r
    return node(u(12))
if __name__ == '__main__':
    rx = re.compile(sys.argv[2] if len(sys.argv) > 2 else '.'); only = int(sys.argv[3]) if len(sys.argv) > 3 else None
    for name, data in sarc(yaz(open(ROMFS + sys.argv[1] + 'Map.szs', 'rb').read())):
        if data[:2] != b'YB': continue
        if not isinstance(root := byml(data), list) or not all(isinstance(x, dict) for x in root): continue
        seen = {}
        def show(o, s, via, depth=0):
            if not isinstance(o, dict) or 'UnitConfigName' not in o: return
            cls = (o.get('UnitConfig') or {}).get('ParameterConfigName', '')
            if rx.search(o['UnitConfigName']) or rx.search(cls):
                t = o['Translate']; sc = o['Scale']
                args = {k: v for k, v in o.items() if k not in ('UnitConfig', 'Translate', 'Rotate', 'Scale', 'Links', 'comment', 'IsLinkDest', 'LayerConfigName', 'PlacementFileName', 'UnitConfigName', 'ModelName', 'ResourceCategory', 'Priority') and v not in (None, '', -1)}
                key = f"{o['UnitConfigName']}({cls}){via} at {t['X']:.0f} {t['Y']:.0f} {t['Z']:.0f} scale {sc['X']} {sc['Y']} {sc['Z']} {args} links {list(o['Links'])}"
                seen.setdefault(key, []).append(s)
            if depth < 4:
                for k, l in o['Links'].items():
                    for x in l: show(x, s, via + '<' + k, depth + 1)
        for s, sc in enumerate(root):
            if only is None or s + 1 == only:
                for lst, objs in sc.items():
                    for o in objs if isinstance(objs, list) else []: show(o, s + 1, '')
        for k, v in seen.items(): print('scenarios', v, k)
