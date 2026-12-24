#!/usr/bin/env python3
"""Build the Christmas demo: ../lambdaspeak-xmas.dsk.  LambdaSpeak 4, GPL-3.

    python3 disk/xmas/mkxmas.py [--check DIR]     needs rasm (or RASM=), PIL, numpy, a C compiler

picture.py draws the scene, xmas.asm is the program, and the music is CANON.OPL of
../adlib (run mkadlib.py there first), which is recorded from the firmware's own tune.
"""
import math, os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, 'tools')]
import amsdos, picture as pic

TEXT = ("MERRY XMAS 2026 FROM THE LAMBDASPEAK AI TEAM!   *   Pachelbel's Canon is playing on an AdLib-compatible OPL3 with "
        "18 channels, and DECtalk is speaking over it - both live on one little card in this CPC.   *   LambdaSpeak AI is the "
        "world's first AI-co-authored hardware for the Amstrad CPC, made in 2026 by LambdaMikel and Claude.   *   It talks, "
        "sings, drums, plays PlayCity, MIDI and MP3, holds your ROMs and is your disc drive. And now it does FM, too!   *   "
        "Thanks to WacKEDmaN (Ultraboost) and Aaron Giles (ymfm) for the FM code, to the CPCWiki forum, and to everybody who "
        "keeps the CPC alive.   *   Have a peaceful Christmas and a happy new year 2027!   *   Any key stops the snow ...")
#  half-beats of 0.3 s after the music's start, and what DECtalk says: Paul, Harry, Kit, Betty
SLEIGHS = (34, 98)
SCRIPT = [(3, "[:np] Merry Christmas twenty twenty six, from the Lambda Speak A I team!"),
          (37, "[:nh] Ho! Ho! Ho!"),
          (49, "[:nk] Look, it is snowing!"),
          (62, "[:nb] The music is an Add Lib sound chip, and I am deck talk. We both live on one little card."),
          (101, "[:nh] Ho! Ho! Ho! Merry Christmas!"),
          (129, "[:np] And a happy new year!")]
HW = [0x14, 0x04, 0x15, 0x1C, 0x18, 0x1D, 0x0C, 0x05, 0x0D, 0x16, 0x06, 0x17, 0x1E, 0x00, 0x1F, 0x0E, 0x07, 0x0F, 0x12, 0x02,
      0x13, 0x1A, 0x19, 0x1B, 0x0A, 0x03, 0x0B]          # firmware colour -> gate array
hw = lambda f: 0x40 | HW[f]


def byte(l, r):
    """two mode 0 pixels, as the gate array wants them"""
    return sum((l >> b & 1) << s for b, s in ((0, 7), (1, 3), (2, 5), (3, 1))) | sum((r >> b & 1) << s for b, s in ((0, 6), (1, 2), (2, 4), (3, 0)))

def db(v, n=32): return ''.join('    db ' + ','.join(str(x & 255) for x in v[i:i + n]) + '\n' for i in range(0, len(v), n))
def addr(y, x=0): return 0xC000 + (y & 7) * 0x800 + (y >> 3) * 80 + x


def main():
    rasm = os.environ.get('RASM') or shutil.which('rasm') or os.path.expanduser('~/claude/midi80/toolchain/rasm/rasm')
    p = pic.draw(); screen = bytearray(0x4000)
    for y in range(200):
        for x in range(80): screen[addr(y, x) - 0xC000] = byte(int(p[y, 2 * x]), int(p[y, 2 * x + 1]))
    with tempfile.TemporaryDirectory() as t:
        w = lambda n, s: open(os.path.join(t, n), 'wb' if isinstance(s, (bytes, bytearray)) else 'w').write(s)
        w('picture.bin', screen)
        w('consts.inc', f'WHITEBYTE equ {byte(pic.WHITE, pic.WHITE)}\nPALEBYTE equ {byte(pic.PALE, pic.PALE)}\nFLY1 equ {SLEIGHS[0]}\nFLY2 equ {SLEIGHS[1]}\n')
        #  a sprite byte -> the bits of the background that stay
        left, right = byte(15, 0), byte(0, 15)
        w('masks.inc', db([(0 if b & left else left) | (0 if b & right else right) for b in range(256)]))
        lines = [addr(min(y, 199)) for y in range(256)]
        w('lines.inc', db([a & 255 for a in lines]) + db([a >> 8 for a in lines]))
        w('sway.inc', db([round(3.2 * math.sin(i * 2 * math.pi / 128) + 1.4 * math.sin(i * 6 * math.pi / 128)) for i in range(256)]))
        s = ''
        for step in (0, 1):
            a = pic.sleigh(step); s += f'sleigh{step}:\n' + db([byte(int(a[y, 2 * x]), int(a[y, 2 * x + 1])) for y in range(13) for x in range(21)], 21)
        inks = pic.INKS; darker = lambda f: 9 * max(0, f // 9 - 1) + 3 * max(0, f // 3 % 3 - 1) + max(0, f % 3 - 1)
        s += 'black:\n' + db([hw(0)] * 17) + 'dim:\n' + db([hw(0)] + [hw(darker(i)) for i in inks]) + 'full:\n' + db([hw(0)] + [hw(i) for i in inks])
        lamps = [6, 18, 24, 20]; s += 'lampcol:\n' + db([hw(c) for c in lamps + lamps[:3]])
        s += 'twinkle1:\n' + db([hw(c) for c in (26, 26, 26, 23, 14, 14, 1, 14, 26, 26, 23, 23, 14, 23, 26, 26)])
        s += 'twinkle2:\n' + db([hw(c) for c in (14, 26, 26, 25, 25, 26, 14, 2, 1, 2, 14, 26, 26, 26, 23, 26)])
        s += 'dots:\n' + db([byte(*(pic.BLUE if v >> k & 1 else pic.WHITE for k in (1, 0))) for v in range(4)])
        s += 'bandlines:\n' + ''.join(f'    dw {addr(pic.BAND + 1 + i)}\n' for i in range(16))
        assert all(32 <= ord(c) < 127 for c in TEXT)
        s += 'text:\n' + db((' ' * 8 + TEXT + ' ' * 24).encode()) + '    db 0\n'
        s += 'script:\n' + ''.join(f'    db {b}\n    dw say{i}\n' for i, (b, _) in enumerate(SCRIPT)) + '    db 255\n    dw 0\n'
        s += ''.join(f'say{i}:\n' + db(x.encode() + b'\r') for i, (_, x) in enumerate(SCRIPT))
        song = open(os.path.join(ROOT, 'disk/adlib/CANON.OPL'), 'rb').read()[128:]
        assert song[0] == 0 and song[-1] == 255
        s += 'song:\n' + db(song); w('xmas.inc', s)
        shutil.copy(os.path.join(HERE, 'xmas.asm'), t)
        r = subprocess.run([rasm, 'xmas.asm', '-ob', 'xmas.bin', '-s', '-os', 'xmas.sym'], cwd=t, stdout=subprocess.PIPE, text=True)
        if r.returncode: sys.exit(r.stdout)
        code = open(t + '/xmas.bin', 'rb').read(); assert len(code) == 0x8000 - 0x1C00, len(code)
        sym = {l.split()[0]: int(l.split()[1].lstrip('#'), 16) for l in open(t + '/xmas.sym') if len(l.split()) > 1}
        print(f"program and tables end at &{sym['PROGEND']:04X} of &4000")
        demo = t + '/XMASDEMO.BIN'; open(demo, 'wb').write(amsdos.header('XMASDEMO.BIN', 0x1C00, len(code), 0x1C00) + code)
        subprocess.run([sys.executable, os.path.join(ROOT, 'tools/mkcpcdisk.py'), t + '/xmas', os.path.join(HERE, 'XMAS.BAS'), demo], check=True, stdout=subprocess.DEVNULL)
        shutil.copy(t + '/xmas.dsk', os.path.join(ROOT, 'disk/lambdaspeak-xmas.dsk'))
        if len(sys.argv) > 2: shutil.copy(t + '/xmas.sym', sys.argv[2])


if __name__ == '__main__':
    main()
