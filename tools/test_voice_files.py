#!/usr/bin/env python3
"""test_voice_files.py PACKS: src/voice_files.h, on .wav files of every kind it should read (made here), damaged ones, and the voice mod in PACKS."""
import array, glob, math, os, random, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); u = lambda d, o: struct.unpack_from('<I', d, o)[0]
MAIN = r'''
#include "voice_files.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {   // FILE: convert. FILE INDEX...: those recordings
    static unsigned char out[0x180000]; FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long length = ftell(f);
    auto read = [&](unsigned at, unsigned char* to, unsigned num) { if ((long)at + num > length) return false; fseek(f, at, SEEK_SET); return fread(to, 1, num, f) == num; };
    if (argc == 2) { unsigned n = voice_files::convert(read, length, out, sizeof(out)); fwrite(out, 1, n, stdout); return !n; }
    voice_files::Archive a; if (!voice_files::open(a, read)) return 1;
    fprintf(stderr, "%u\n", a.num);
    for (int i = 2; i < argc; i++) { unsigned n = voice_files::recording(a, atoi(argv[i]), read, out, sizeof(out)), h = voice_files::hash(out, n); printf("%u %u\n", n, h); } }'''
def riff(fmt, bits, ch, rate, samples, extra=b''):
    pack = {8: lambda x: bytes([int(x * 127) + 128]), 16: lambda x: struct.pack('<h', int(x * 32767)), 24: lambda x: struct.pack('<i', int(x * 8388607))[:3],
            32: (lambda x: struct.pack('<f', x)) if fmt == 3 else lambda x: struct.pack('<i', int(x * 2147483647))}[bits]
    d = b''.join(pack(x) * ch for x in samples); f = struct.pack('<HHIIHH', fmt, ch, rate, rate * ch * bits // 8, ch * bits // 8, bits)
    b = b'WAVEfmt ' + struct.pack('<I', len(f)) + f + extra + b'data' + struct.pack('<I', len(d)) + d; return b'RIFF' + struct.pack('<I', len(b)) + b
with tempfile.TemporaryDirectory() as tmp:
    exe = tmp + '/v'; subprocess.run(['g++', '-std=c++20', '-O1', '-fsanitize=undefined', '-fsanitize-undefined-trap-on-error', '-I', HERE + '/../src', '-x', 'c++', '-', '-o', exe], input=MAIN.encode(), check=True)
    def run(d, *a):
        open(tmp + '/f', 'wb').write(d); r = subprocess.run([exe, tmp + '/f', *a], stdout=subprocess.PIPE); assert r.returncode in (0, 1), r.returncode; return r.stdout
    for fmt, bits, ch, rate in [(1, 16, 1, 44100), (1, 16, 2, 48000), (1, 24, 2, 44100), (3, 32, 2, 96000), (1, 8, 1, 11025), (1, 32, 1, 32000), (1, 16, 2, 22050)]:
        wave = [0] * (rate // 10) + [0.3 * math.sin(i * 440 * math.tau / rate) for i in range(rate)] + [0] * (rate // 2)
        d = run(riff(fmt, bits, ch, rate, wave, b'LIST' + struct.pack('<I', 5) + b'abcde\0')); assert d, (fmt, bits, ch, rate)
        assert u(d, 12) == len(d) and d[:4] == b'FWAV' and d[0x40:0x44] == b'INFO' and d[0xa0:0xa4] == b'DATA'; r, n = u(d, 0x4c), u(d, 0x54); s = array.array('h', d[0xc0:0xc0 + 2 * n])
        crossings = sum(1 for a, b in zip(s, s[1:]) if a < 0 <= b); seconds = n / r
        assert 0.95 < seconds < 1.15 and abs(crossings - 440) < 6 and 8000 < max(s) < 9500, (fmt, bits, ch, rate, seconds, crossings, max(s))
    good = riff(1, 16, 2, 44100, [0.2] * 3000); rnd = random.Random(1)
    for i in range(400): b = bytearray(good[:rnd.randrange(len(good))]); [b.__setitem__(rnd.randrange(min(60, len(b))), rnd.randrange(256)) for _ in range(3) if b]; run(bytes(b))
    print('.wav files are right')
    for mod in glob.glob(glob.escape(sys.argv[1]) + '/**/SeResourceStd2nd.aras', recursive=True):
        v = open(HERE + '/../characters/romfs/SoundData/Voices.bin', 'rb').read(); num = u(v, 8); r = [struct.unpack_from('<HBBI', v, 20 + 8 * i) for i in range(num)]
        out = subprocess.run([exe, mod, *(str(x[0]) for x in r)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True); assert int(out.stderr) == u(v, 4)
        got = [tuple(map(int, l.split())) for l in out.stdout.split(b'\n') if l]; new = [g for g, x in zip(got, r) if g[0] and g[1] != x[3]]; assert new
        print(os.path.basename(os.path.dirname(os.path.dirname(os.path.dirname(mod)))), len(new), 'of', num, 'are its own,', sum(g[0] for g in new), 'bytes')
