#!/usr/bin/env python3
"""Upload a .dsk into the card's PSRAM, so the FDC emulation has a disc.

    tools/dskloader.py disk/lambdaspeak-ai.dsk [/dev/ttyACM0]

The console protocol is DSK + a 4-byte little-endian length + the bytes.
Unlike `ROM`, this writes no flash: PSRAM is memory, so nothing parks a core
and the CPC can stay switched on throughout.

**Pacing.** The firmware reads these bytes in the main loop, the same one that
services the CPC bus and refills the audio ring, one getchar per pass. At
115200 baud a byte arrives every 87 us and a pass is about 12 us, so the loop
is not the limit -- but the USB CDC buffer is 64 bytes, and a loop that stalls
(a flash commit, a speech chunk) drops whatever arrives meanwhile. So this
sends in modest chunks with a gap, exactly as romloader.py learned to.
"""
import sys, time, struct

try:
    import serial
except ImportError:
    sys.exit("needs pyserial: pip install pyserial")

CHUNK = 256
GAP   = 0.012          # romloader.py's figure, for the same reason


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = sys.argv[1]
    port = sys.argv[2] if len(sys.argv) > 2 else '/dev/ttyACM0'

    img = open(path, 'rb').read()
    if len(img) < 0x100:
        sys.exit("%s is too small to be a .dsk" % path)
    #  Check the container here rather than let the card refuse it after a
    #  200 KB upload: a CPCEMU image starts "MV - CPC", an extended one
    #  "EXTENDED".
    head = img[:8]
    if head not in (b'MV - CPC', b'EXTENDED'):
        sys.exit("%s does not start with MV - CPC or EXTENDED -- not a .dsk"
                 % path)

    print("%s: %d bytes, %s" % (path, len(img), head.decode('latin1')))
    p = serial.Serial(port, 115200, timeout=2)
    time.sleep(0.3)
    p.reset_input_buffer()

    p.write(b'DSK' + struct.pack('<I', len(img)))
    p.flush()
    time.sleep(0.05)

    sent = 0
    while sent < len(img):
        n = p.write(img[sent:sent + CHUNK])
        p.flush()
        sent += CHUNK
        time.sleep(GAP)
        if (sent // CHUNK) % 64 == 0:
            print("  %d/%d" % (min(sent, len(img)), len(img)))

    #  Everything the card said, including its own progress lines.
    t0 = time.time()
    out = b''
    while time.time() - t0 < 4.0:
        out += p.read(4096)
    p.close()
    sys.stdout.write(out.decode('utf-8', 'replace'))
    if b'loaded' not in out:
        sys.exit("the card did not report a loaded image")


main()
