# compare.py OUT: dark frames of player 2's side, and his side with player 1 near / far
import subprocess, numpy as np, re, sys
from PIL import Image
O = sys.argv[1]; W, H = 960, 524; top, bot = 36, 512
ev = [(int(a), int(b)) for a, b in re.findall(r'FAR (\d) frame (\d+)', open(O + '/ryu.log', errors='replace').read())]
pairs = [(b - 6, b + 194) for f, b in ev if f]; want = {x for p in pairs for x in p}; got = {}; left = {}; seen = {}
p = subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-i', O + '/v.mkv', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
while len(b := p.stdout.read(W * H * 3)) == W * H * 3:
    f = np.frombuffer(b, np.uint8).reshape(H, W, 3); g = f.mean(2); h = (bot - top) / 12
    n = sum(int(g[int(top + h * (k + .5)) - 3:int(top + h * (k + .5)) + 3, 479].mean() > 128) << k for k in range(12))
    seen[n] = g[100:490, 485:900].mean() < 40
    for w in want:
        if (w & 4095) in (n, n + 1) and w not in got: got[w] = f[top:bot, 485:904].copy(); left[w] = f[top:bot, 56:475].copy()
print('frames', len(seen), 'dark', sum(seen.values())); rows = []
for a, b in pairs:
    if a in got and b in got:
        d = abs(got[a].astype(int) - got[b]).mean(2); print(a, b, 'mean', d.mean().round(2), '>40:', (d > 40).mean().round(4)); rows.append(np.vstack([got[a], got[b]]))
if rows: Image.fromarray(np.hstack(rows[:7])).save(O + '/nearfar.png')
near = [a for a, b in pairs if a in left]       # player 1's side, as player 2's camera turns
for a in near[1:]: d = abs(left[near[0]].astype(int) - left[a]).mean(2); print('p1 side', a, 'mean', d.mean().round(2), '>40:', (d > 40).mean().round(4))
if near: Image.fromarray(np.hstack([np.vstack([left[a], got[a]]) for a in near[:7]])).save(O + '/p1side.png')
