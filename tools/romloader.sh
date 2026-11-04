#!/bin/bash
# Start the ROM loader.  GPL-3.
#
#     tools/romloader.sh            the card, wherever it is
#     tools/romloader.sh /dev/ttyACM1
#
# Two tabs: the ROM slots, and the 54 flash disc slots. One pulldown per slot;
# changing one changes the slot. The images in
# the sibling repos are offered by name, so putting the vector head back is
# two clicks. README.md has the rest.
#
# This exists because the two things that stop it starting are both quiet:
# tkinter is a separate package on most distributions, and pyserial is not in
# the standard library. Python's own message for either is a bare ImportError
# three frames deep, so they are checked here and named instead.
set -e
cd "$(dirname "$0")/.."

PY=${PYTHON:-python3}
command -v "$PY" >/dev/null || { echo "$PY not found. PYTHON=/path/to/python3 $0" >&2; exit 1; }

missing=
"$PY" -c 'import tkinter' 2>/dev/null || missing="$missing tkinter"
"$PY" -c 'import serial'  2>/dev/null || missing="$missing pyserial"
if [ -n "$missing" ]; then
    echo "missing:$missing" >&2
    case "$missing" in *tkinter*)  echo "  tkinter:  sudo apt install python3-tk" >&2;; esac
    case "$missing" in *pyserial*) echo "  pyserial: pip install pyserial  (or apt install python3-serial)" >&2;; esac
    exit 1
fi

# Say which port it will open, because "it says no card" is usually this.
if [ -z "$1" ]; then
    first=$(ls /dev/ttyACM* /dev/cu.usbmodem* 2>/dev/null | head -1 || true)
    [ -n "$first" ] && echo "card looks like $first" \
                    || echo "no /dev/ttyACM* -- plug the card in, or use Rescan in the window"
fi

exec "$PY" -I tools/romloader.py "$@"
