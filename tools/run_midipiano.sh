#!/bin/bash
# Watch |MIDIPIANO's MIDI stream in MAME.  GPL-3.
#
#     tools/run_midipiano.sh
#
# emu/midipiano.lua taps &FBEE, decodes what the ROM writes as MIDI, and
# presses and releases matrix keys on a schedule -- which is the only way to
# test this command, because the whole difference between it and |PIANO is
# that it notices a key being LET GO.
set -e
cd "$(dirname "$0")/.."
[ -f roms/LSAI.ROM ] || { echo "roms/LSAI.ROM is missing -- rasm rom/lsairom.asm" >&2; exit 1; }

VH=${VH:-../animated-speaking-cpc-vector-head}
[ -f "$VH/src/tools.sh" ] || {
    echo "the vector head repo is where the MAME toolchain lives; set VH=/path/to it" >&2
    exit 1; }
. "$VH/src/tools.sh"
need MAME mame

export SNAPDIR=${SNAPDIR:-$(mktemp -d)}
echo "screenshots in $SNAPDIR"
exec env -u WAYLAND_DISPLAY GDK_BACKEND=x11 xvfb-run -a \
  "$MAME" -rompath "$CPCROMS" ${VIDEO:--video none} -sound none -nothrottle \
  ${MACH:-cpc464} -exp rom -rom1 roms/LSAI.ROM \
  -autoboot_script emu/midipiano.lua
