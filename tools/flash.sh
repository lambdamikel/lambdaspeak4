#!/bin/bash
# Reflash the card over USB. No BOOTSEL button, no sudo, no picotool.
#
#     ./tools/flash.sh                       # firmware/build/lambdaspeak4.uf2
#     ./tools/flash.sh path/to/other.uf2
#
# Opening the USB serial port at 1200 baud and closing it is a Pico SDK
# convention: stdio treats it as "reboot into BOOTSEL". That works whatever is
# already flashed, which is why it beats the firmware's own BL command.
#
# picotool is not usable here -- it reports "unable to connect, maybe try
# sudo" for both the serial and the BOOTSEL device, and there is no
# passwordless sudo. The mass-storage copy needs no privileges.
#
# NEVER run this while a diagnostic trace is being collected: reflashing
# resets the board and the trace lives in RAM. Check with whoever is at the
# CPC if it is powered on.
set -e
cd "$(dirname "$0")/.."
UF2=${1:-firmware/build/lambdaspeak4.uf2}
# The card is not always ttyACM0 -- an FTDI cable or another board shifts it.
PORT=${PORT:-$(ls /dev/ttyACM* 2>/dev/null | head -1)}
PORT=${PORT:-/dev/ttyACM0}
MOUNT=${MOUNT:-/media/$USER/RP2350}

[ -f "$UF2" ] || { echo "no such file: $UF2" >&2; exit 1; }

if [ -e "$PORT" ]; then
    echo "resetting $PORT into BOOTSEL (1200 baud)"
    # stty alone is enough: it opens, sets the rate and closes.
    stty -F "$PORT" 1200 >/dev/null 2>&1 || true
    sleep 1
else
    echo "$PORT is not there; assuming the card is already in BOOTSEL"
fi

echo -n "waiting for $MOUNT "
for _ in $(seq 1 100); do
    [ -d "$MOUNT" ] && break
    sleep 0.2; echo -n .
done
echo
[ -d "$MOUNT" ] || { echo "$MOUNT never appeared. Hold BOOTSEL and replug." >&2; exit 1; }

# The automounter sometimes has the volume up before it is writable, and the
# copy then fails with EACCES. Retry rather than give up -- this is a real
# failure that cost a confusing "permission denied" more than once.
for _ in $(seq 1 12); do
    if cp "$UF2" "$MOUNT/" 2>/dev/null; then ok=1; break; fi
    sleep 0.5
done
[ -n "${ok:-}" ] || { echo "could not write to $MOUNT" >&2; exit 1; }
sync
echo "copied $(basename "$UF2") ($(stat -c%s "$UF2") bytes)"

echo -n "waiting for $PORT to come back "
for _ in $(seq 1 100); do
    [ -e "$PORT" ] && break
    sleep 0.2; echo -n .
done
echo
[ -e "$PORT" ] && echo "done -- the card is running." \
               || echo "flashed, but $PORT has not reappeared yet."
