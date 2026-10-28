#!/bin/bash
# Exercise roms/LSAI.ROM in MAME against a stand-in card.  GPL-3.
#
#     tools/run_rom.sh
#
# MAME has an SSA-1 at &FBEE but not this card, so emu/romtest.lua answers in
# its place: it logs every byte the ROM writes, serves the five-step getter
# handshake from a fixed fake clock, and collects the text after &E8/&E9. Then
# it types a few RSX commands and prints what reached the bus.
#
# This exists because fifty-two RSXs went onto the card untested, and the first
# three Mike tried -- |SAY, |SPO, |BIGCLOCK -- all failed with nothing to look
# at but a silent CPC. A wrong command byte, a wrong string descriptor and a
# card in the wrong mode are indistinguishable from there, and obvious here.
set -e
cd "$(dirname "$0")/.."
[ -f roms/LSAI.ROM ] || { echo "roms/LSAI.ROM is missing -- rasm rom/lsairom.asm" >&2; exit 1; }

VH=${VH:-../animated-speaking-cpc-vector-head}
[ -f "$VH/src/tools.sh" ] || {
    echo "the vector head repo is where the MAME toolchain lives; set VH=/path/to it" >&2
    exit 1; }
. "$VH/src/tools.sh"
need MAME mame

exec env -u WAYLAND_DISPLAY GDK_BACKEND=x11 xvfb-run -a \
  "$MAME" -rompath "$CPCROMS" -video none -sound none \
  ${MACH:-cpc6128} -exp rom -rom1 roms/LSAI.ROM \
  -autoboot_script emu/romtest.lua
