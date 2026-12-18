#!/usr/bin/env python3
"""voices.py OUT: the file src/voice.cpp works with (SoundData/Voices.bin). In it: which recordings of the game are Mario's voice,
when each is played (from their names, WsPvJump00...), and a silent one.
voices.py MOD OUT [VOLUME]: makes a voice mod (a whole SeResourceStd2nd.aras, 118 MB) small, for a character's folder: only those of
Mario's recordings that it changes, VOLUME times as loud."""
import os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); game = os.path.join(HERE, '../../romfs')
u = lambda d, o: struct.unpack_from('<I', d, o)[0]
SOUND = 'SoundData/SeResourceStd2nd.aras'
# when it is played: voice_files::Action. The first one that a name begins with counts
ACTIONS = (('Sleep', 10), ('Tired', 9), ('WaitCold', 11), ('Demo024Get Demo025Get RcGetPrize', 6), ('DamageLast DeadFall DemoMofumofu', 8),
           ('Damage Demo002 Demo021 LandStiffen PushedBack', 7), ('Jump LandJump BubbleLauncherJump HeadSlide D023_1HomeLaunch', 2), ('Throw', 3), ('Grab', 4), ('Kick', 5), ('', 1))
def action(name): name = name[name.index('Pv') + 2:]; return next(a for words, a in ACTIONS for word in words.split() or [''] if name.startswith(word))
def fnv(d):
    h = 0x811c9dc5
    for x in d: h = (h ^ x) * 0x01000193 & 0xffffffff
    return h
def group(path):
    """what is in a sound group: {file number: file}"""
    g = open(path, 'rb').read(); g = g[u(g, 12):]; info, files = (u(g, 0x14 + 12 * i + 4) + 8 for i in (0, 1)); r = {}
    for i in range(u(g, info)):
        p = info + u(g, info + 8 + 8 * i); a = files + u(g, p + 8); r[u(g, p)] = g[a:a + u(g, p + 12)]
    return r
def waves(files):
    """the recordings in its biggest wave archive, and the number of that file"""
    n = max((k for k in files if files[k][:4] == b'FWAR'), key=lambda k: len(files[k])); w = files[n]
    info, data = (u(w, 0x14 + 12 * i + 4) + 8 for i in (0, 1))
    return [w[data + a:data + a + s] for a, s in (struct.unpack_from('<II', w, info + 8 + 12 * i) for i in range(u(w, info)))], n
def recordingNames(files, archive):
    """{recording in the archive: name of the sound that plays it}, from the list of all sounds"""
    d = open(f'{game}/SoundData/SeData.bfsar', 'rb').read(); at = {struct.unpack_from('<H', d, 0x14 + 12 * i)[0]: u(d, 0x18 + 12 * i) + 8 for i in range(3)}
    strings, info = at[0x2000], at[0x2001]; strings += u(d, strings + 4)
    table = {struct.unpack_from('<H', d, info + 8 * i)[0]: info + u(d, info + 4 + 8 * i) for i in range(7)}
    entries = lambda t: [t + u(d, t + 8 + 8 * i) for i in range(u(d, t))]
    def name(p):
        if not u(d, p + 20) & 1: return ''
        s = strings + 4 + 12 * u(d, p + 24); s = strings + u(d, s + 4); return d[s:d.index(0, s)].decode()
    ours = {i for i, p in enumerate(entries(table[0x2103])) if u(d, p) == archive}; r = {}
    for p in entries(table[0x2100]):
        w = files.get(u(d, p), b'')
        if struct.unpack_from('<H', d, p + 12)[0] != 0x2202 or w[:4] != b'FWSD': continue
        i = u(w, 0x18) + 8; ids, sounds = i + u(w, i + 4), i + u(w, i + 12); s = sounds + u(w, sounds + 8 + 8 * u(d, p + u(d, p + 16))); notes = s + u(w, s + 20)
        for k in range(u(w, notes)):
            x = ids + 4 + 8 * u(w, notes + u(w, notes + 8 + 8 * k))
            if u(w, x) & 0xffffff in ours: r.setdefault(u(w, x + 4), name(p))
    return r
def quieter(w, tool, volume):
    """a wave file (FWAV, DSP ADPCM without loops) volume times as loud"""
    w = bytearray(w); info, data = u(w, 0x18), u(w, 0x24)
    assert w[:4] == b'FWAV' and w[info:info + 4] == b'INFO' and w[data:data + 4] == b'DATA' and w[info + 8] == 2 and not w[info + 9]
    num, table = u(w, info + 0x14), info + 0x1c
    for i in range(u(w, table)):
        channel = table + u(w, table + 8 + 8 * i); start = data + 8 + u(w, channel + 4); adpcm = channel + u(w, channel + 12)
        size = num // 14 * 8 + (1 + (num % 14 + 1) // 2 if num % 14 else 0); assert start + size <= len(w) and not any(w[adpcm + 34:adpcm + 38])
        new = subprocess.run([tool, str(volume)], input=bytes(w[adpcm:adpcm + 32]) + struct.pack('<I', num) + bytes(w[start:start + size]), stdout=subprocess.PIPE, check=True).stdout
        assert len(new) == size; w[start:start + size] = new; struct.pack_into('<H', w, adpcm + 32, new[0])    # the decoder's first state
    return bytes(w)
def fwav(samples, rate):
    """a wave file of 16-bit samples, one channel"""
    body = struct.pack(f'<{len(samples)}h', *samples); body = body.ljust(len(body) + 31 & ~31, b'\0')
    info = struct.pack('<4sIBBHIIIII', b'INFO', 0x60, 1, 0, 0, rate, 0, len(samples), 0, 1)
    # the table of channels is at info + 0x1c: its size, then references from there; the samples' place is from data + 8
    info += struct.pack('<II', 0x7100, 12) + struct.pack('<IIIII', 0x1f00, 0x18, 0, 0, 0); info = info.ljust(0x60, b'\0')
    data = struct.pack('<4sI', b'DATA', 0x20 + len(body)) + bytes(0x18) + body
    head = struct.pack('<4sHHIIHH', b'FWAV', 0xfeff, 0x40, 0x10200, 0x40 + len(info) + len(data), 2, 0) + struct.pack('<IIIIII', 0x7000, 0x40, len(info), 0x7001, 0x40 + len(info), len(data))
    return head.ljust(0x40, b'\0') + info + data


def small(recordings, num):
    """{recording: file} as an .aras with nothing else in it, as voice_files::open reads it"""
    table = struct.pack('<II', num, 0); data = b''
    for i in range(num):
        w = recordings.get(i, b''); table += struct.pack('<III', len(data), len(w), 0x1f00); data += w.ljust(len(w) + 63 & ~63, b'\0')
    info = struct.pack('<4sI', b'INFO', len(table) + 8) + table; info = info.ljust(len(info) + 63 & ~63, b'\0'); data = struct.pack('<4sI', b'DATA', len(data) + 8) + data
    size = 0x40 + len(info) + len(data)
    war = struct.pack('<4sHHIIHHIIIIII', b'FWAR', 0xfeff, 0x40, 0x10000, size, 2, 0, 0x6800, 0x40, len(info), 0x6801, 0x40 + len(info), len(data)).ljust(0x40, b'\0') + info + data
    info = struct.pack('<4sI', b'INFO', 0x28) + struct.pack('<IIIIIII', 1, 0x7900, 12, 0, 0x1f00, 0, size); info = info.ljust(0x40, b'\0'); files = struct.pack('<4sI', b'FILE', size + 8) + war
    group = struct.pack('<4sHHIIHHIIIIII', b'FGRP', 0xfeff, 0x40, 0x10000, 0x80 + len(files), 2, 0, 0x7800, 0x40, len(info), 0x7801, 0x80, len(files)).ljust(0x40, b'\0') + info + files
    return struct.pack('<4sHHIIHH', b'SARC', 0x14, 0xfeff, 0x40 + len(group), 0x40, 0x100, 0).ljust(0x40, b'\0') + group

if __name__ == '__main__':
    files = group(f'{game}/{SOUND}'); mario, archive = waves(files)
    names = {i: n for i, n in sorted(recordingNames(files, archive).items()) if n.startswith(('WsPv', 'WsrPv')) and n != 'WsPvDummy'}
    if len(sys.argv) > 2:
        theirs, _ = waves(group(sys.argv[1])); assert len(mario) == len(theirs); volume = float(sys.argv[3]) if len(sys.argv) > 3 else 1
        with tempfile.TemporaryDirectory() as tmp:
            tool = tmp + '/adpcm_gain'; subprocess.run(['gcc', '-O2', '-o', tool, HERE + '/adpcm_gain.c'], check=True)
            new = {i: quieter(theirs[i], tool, volume) if volume != 1 else theirs[i] for i in names if theirs[i] != mario[i]}
        result = small(new, len(mario)); print(len(new), 'of', len(names), 'recordings,', len(result) >> 10, 'KB')
    else:
        at = 20 + 8 * len(names) + 63 & ~63; silence = fwav([0] * 800, 16000); table = b''.join(struct.pack('<HBBI', i, 0, action(n), fnv(mario[i])) for i, n in names.items())
        result = (struct.pack('<4sIIII', b'VOI4', len(mario), len(names), at, at + len(silence)) + table).ljust(at, b'\0') + silence; print(len(names), 'recordings of Mario')
    os.makedirs(os.path.dirname(os.path.abspath(sys.argv[-1] if len(sys.argv) == 2 else sys.argv[2])), exist_ok=True); open(sys.argv[1] if len(sys.argv) == 2 else sys.argv[2], 'wb').write(result)
