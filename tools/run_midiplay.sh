#!/bin/bash
# Does MPLAY.BIN stream a song to &FBEE correctly?
#
#     ./run_midiplay.sh           # the first 400 bytes
#     LIMIT=1200 ./run_midiplay.sh
#
# Boots the demo disc in MAME, runs ALFEA.BAS, taps &FBEE and compares every
# byte the CPC wrote against the song data in disk/asm/ALF.BIN. No card is
# emulated and none is needed -- the player writes to the port regardless,
# and what is being tested is the player and the song format, not the card.
#
# This is also where the pacing numbers in firmware/serial_hw.c come from:
# the tap records the frame each byte went out on, so the burst rate is
# measurable rather than guessed.
set -e
cd "$(dirname "$0")/.."
: "${MAME:=mame}"
: "${CPCROMS:=$HOME/claude/cpc/mame-roms}"
command -v "$MAME" >/dev/null || { echo "mame not found; set MAME=" >&2; exit 1; }
[ -d "$CPCROMS" ] || { echo "CPC ROMs not found at $CPCROMS; set CPCROMS=" >&2; exit 1; }

OUT=$(env -u WAYLAND_DISPLAY GDK_BACKEND=x11 xvfb-run -a \
      "$MAME" -rompath "$CPCROMS" -video none -sound none \
      cpc6128 -flop1 disk/lambdaspeak-ai.dsk \
      -autoboot_script emu/midiplay.lua 2>&1 | grep "^=== " || true)

python3 -I - "$OUT" <<'PY'
import sys, re, collections
txt = sys.argv[1]
m = re.search(r'=== stream: (.*)', txt)
if not m: sys.exit('FAIL: the emulated machine produced no stream\n' + txt)
ev = [tuple(map(int, t.split(':'))) for t in m.group(1).split()]
if len(ev) < 20: sys.exit('FAIL: only %d writes to &FBEE' % len(ev))

# The first two writes are ALFEA.BAS's own: &FF to reset, &EA for the mode.
if ev[0][1] != 0xFF or ev[1][1] != 0xEA:
    sys.exit('FAIL: expected &FF then &EA first, got %d then %d'
             % (ev[0][1], ev[1][1]))
song = ev[2:]

d = open('disk/asm/ALF.BIN', 'rb').read()[128:15916+128]
expect, got = list(d[1::2]), [b for _, b in song]
for i, (a, b) in enumerate(zip(got, expect)):
    if a != b:
        sys.exit('FAIL: byte %d is %d, the song says %d' % (i, a, b))
print('=== %d bytes, byte-for-byte identical to ALF.BIN' % len(got))

# Pacing, which is the other thing worth knowing.
f0 = song[0][0]
burst = [e for e in song if e[0] <= f0 + 4]
us = (burst[-1][0] - burst[0][0] + 1) * 20000.0 / len(burst)
per = collections.Counter(f for f, _ in song)
print('=== opening burst %d bytes at %.0f us/byte; busiest frame %d bytes '
      '(%.0f us/byte). The wire needs 320 us.'
      % (len(burst), us, max(per.values()), 20000.0 / max(per.values())))
print('=== PASS')
PY
