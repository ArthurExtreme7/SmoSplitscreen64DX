#!/usr/bin/env python3
# Looks the 1.0.0 game up in the Ghidra dump: fn.py n REGEX (names) | f REGEX|ADDR (decompiled) | x REGEX|ADDR (callers)
import os, re, sys, pickle
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../main_Odyssey_Ghidra_Dump/')
C = os.path.expanduser('~/.cache/smo-fn.pkl'); SRC = D + 'functions/functions.c'
def load():
    if os.path.exists(C): return pickle.load(open(C, 'rb'))
    names = {}
    for l in open(D + 'analysis/comments.tsv', errors='replace'):
        p = l.rstrip('\n').split('\t')
        if len(p) > 2 and p[1] == 'PLATE': names.setdefault(p[0], p[2].replace('\\n', ' '))
    idx, pos, last = {}, 0, None
    for l in open(SRC, 'rb'):
        if l.startswith(b'/* FUNCTION '):
            m = re.search(rb'^/\* FUNCTION (.*?) @ ([0-9a-f]+) ', l)
            if m:
                a = m[2].decode()
                if last: idx[last][1] = pos
                idx[a] = [pos, 0]; last = a; names.setdefault(a, m[1].decode())
        pos += len(l)
    idx[last][1] = pos
    pickle.dump((names, idx), open(C, 'wb')); return names, idx
names, idx = load()
def find(q): return [q] if q in idx else sorted(a for a in idx if re.search(q, names.get(a, '')))
def body(a):
    with open(SRC, 'rb') as f: f.seek(idx[a][0]); return f.read(idx[a][1] - idx[a][0]).decode(errors='replace')
if __name__ == '__main__':
    cmd, qs = sys.argv[1], sys.argv[2:]
    if cmd == 'n':
        for q in qs:
            for a in find(q): print(a, names[a][:170])
    elif cmd == 'f':
        for q in qs:
            for a in find(q):
                print('////', a, names[a][:200])
                for l in body(a).split('\n')[2:]:
                    if l.strip() and not re.match(r'^\s+(undefined\d*|int|uint|long|ulong|float|char|bool|byte|code|undefined\w*|ulonglong|ushort|short) [\s*]*\w+( \[\d+\])?;$', l) and l.strip() not in '{}': print(l[:150])
    elif cmd == 'x':
        want = {a for q in qs for a in find(q)}; import bisect
        ks = sorted(idx)
        for l in open(D + 'references/references.tsv'):
            p = l.split('\t')
            if len(p) > 2 and p[1] in want:
                i = bisect.bisect(ks, p[0]) - 1; print(names[p[1]][:60], '<-', ks[i], names[ks[i]][:130], p[2].strip()[:20])
