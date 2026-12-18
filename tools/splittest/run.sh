#!/bin/bash
# run.sh FROM TO OUT (after building the mod itself: the game files are taken from there): builds the mod with the test, runs it in Ryujinx with a data dir of its own, records FROM..TO (seconds)
NSP="${SMO_NSP:?set SMO_NSP to the path of your Super Mario Odyssey 1.0.0 NSP}"
D=$(cd "$(dirname "$0")" && pwd); H=$D/../..; H=$(cd $H && pwd); O=$3; P=/tmp/splittest-$UID
R=$HOME/.var/app/app.ryujinx.Ryujinx/config/Ryujinx; T=$HOME/.switch/smo-2p-test
flatpak ps --columns=application | grep -q Ryujinx && { echo "a Ryujinx session is open: not running"; exit 1; }
mkdir -p $P/src $O
for f in CMakeLists.txt config include lib sys libsm64; do [ -e $P/$f ] || cp -rs $H/$f $P/$f 2>/dev/null || ln -s $H/$f $P/$f; done
rm -rf $P/syms; cp -r $H/syms $P/; cp -r $H/src/* $P/src/; cp $D/${TEST:-test.inc} $P/src/test.inc; [ -n "$TIMELINE" ] && cp $D/mario64/$TIMELINE.timeline $P/src/timeline.inc && cp $D/mario64/$TIMELINE.events $P/src/events.inc; python3 $D/patch.py $P/src/main.cpp || exit 1
(echo "@smo:100"; grep -ohE '_ZN[A-Za-z0-9_]+' $D/${TEST:-test.inc} $P/src/main.cpp | sort -u | while read s; do grep -rqxF "$s" $P/syms || echo $s; done) > $P/syms/test.sym
mkdir -p $P/build $P/tools && echo "pass" > $P/tools/deploy_romfs.py && cd $P/build && cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null 2>&1; ninja > $O/build.log 2>&1 || { grep -E "error|undefined" $O/build.log; tail -3 $O/build.log; exit 1; }
rm -rf $T/sdcard/atmosphere/contents/* $T/mods; mkdir -p $T/mods/contents; cp -r sd/atmosphere/contents/0100000000010000 $T/mods/contents/; cp -r $H/build/sd/atmosphere/contents/0100000000010000/romfs $T/mods/contents/0100000000010000/
flatpak run --filesystem=$T --filesystem=$R/system:ro app.ryujinx.Ryujinx --root-data-dir $T "$NSP" > $O/ryu.log 2>&1 &
S=$(date +%s); sleep 3; ID=$(flatpak ps --columns=instance,application | awk '/Ryujinx/{print $1}')
while [ $(( $(date +%s)-S )) -lt $1 ]; do sleep 0.3; done
WID=$(python3 - <<'W'
from Xlib import display
d=display.Display(); best=(0,0)
def walk(w):
    global best
    try: n=w.get_wm_name()
    except Exception: n=None
    if n and 'Ryujinx' in str(n):
        g=w.get_geometry(); best=max(best,(g.width*g.height,w.id))
    for c in w.query_tree().children: walk(c)
walk(d.screen().root); print(best[1])
W
)
[ "${WID:-0}" -gt 0 ] || { echo 'no Ryujinx window'; tail -3 $O/ryu.log; [ -n "$ID" ] && flatpak kill $ID; exit 1; }   # window 0 is the whole desktop
ffmpeg -loglevel error -y -f x11grab -framerate ${FPS:-60} -window_id $WID -i ${DISPLAY:-:0} -t $(($2-$1)) -vf scale=960:524:flags=neighbor -c:v libx264 -preset ultrafast -qp 18 $O/v.mkv
[ -n "$ID" ] && flatpak kill $ID
grep -aE "\|E\||Unhandled|abort|Crash" $O/ryu.log | cut -c1-200 | tail -8
