#!/usr/bin/env python3
"""Makes src/psg_blep.h: the filtered edge psg.c adds for every step of a chip's
output. LambdaSpeak 4, GPL-3.

A row is a windowed-sinc low-pass, sampled where the edge falls between two
output samples. Each row sums to exactly 32768, so the running sum psg.c keeps
lands on the chip's true level after every edge and can never drift."""
import math, sys
PHASES, TAPS, CUT, BETA = 64, 16, 0.43, 5.5     # CUT: of the output rate

def i0(x):
    s = t = 1.0
    for k in range(1, 30):
        t *= (x / (2 * k)) ** 2; s += t
    return s

rows = []
for p in range(PHASES):
    r = []
    for i in range(TAPS):
        x = i + 1 - TAPS / 2 - (p + 0.5) / PHASES
        u = x / (TAPS / 2)
        w = i0(BETA * math.sqrt(1 - u * u)) / i0(BETA) if abs(u) < 1 else 0.0
        a = 2 * CUT * x
        r.append(w * (math.sin(math.pi * a) / (math.pi * a) if a else 1.0))
    q = [round(v * 32768 / sum(r)) for v in r]
    q[max(range(TAPS), key=lambda i: q[i])] += 32768 - sum(q)
    assert sum(q) == 32768 and max(map(abs, q)) < 32768
    rows.append(q)
o = open(sys.argv[1], 'w') if len(sys.argv) > 1 else sys.stdout
o.write('/* Made by host/mkblep.py -- change that, not this. LambdaSpeak 4, GPL-3. */\n'
        f'#define BLEP_PHASES {PHASES}\n#define BLEP_TAPS   {TAPS}\n'
        'static int16_t blep[BLEP_PHASES][BLEP_TAPS] LS4_HOT_DATA = {\n')
for q in rows: o.write('    { ' + ', '.join(f'{v:5d}' for v in q) + ' },\n')
o.write('};\n')
