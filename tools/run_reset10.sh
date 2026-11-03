#!/bin/bash
# Play ReSeT #10 -- the PlayCity music disc -- in MAME and record what it
# writes to the PlayCity ports.  GPL-3.
#
#     DSK=/path/to/ReSeT10.dsk tools/run_reset10.sh
#
# Two things come out of this: emu/traces/reset10.txt, the demo's real register
# stream for host/pcreplay to render through playcity.c, and reset10-mame.wav,
# MAME's own PlayCity rendering it to compare against.
set -e
cd "$(dirname "$0")/.."
DSK=${DSK:?set DSK to ReSeT10.dsk}
[ -f "$DSK" ] || { echo "no such disc: $DSK" >&2; exit 1; }

VH=${VH:-../animated-speaking-cpc-vector-head}
. "$VH/src/tools.sh"
need MAME mame

mkdir -p emu/traces
export PCTRACE=${PCTRACE:-emu/traces/reset10.txt}
export PCFRAMES=${PCFRAMES:-1500}

exec env -u WAYLAND_DISPLAY GDK_BACKEND=x11 xvfb-run -a \
  "$MAME" -rompath "$CPCROMS" -video none -nothrottle \
  cpc6128 -exp playcity -flop1 "$DSK" \
  -wavwrite "${WAV:-emu/traces/reset10-mame.wav}" \
  -autoboot_script emu/reset10.lua
