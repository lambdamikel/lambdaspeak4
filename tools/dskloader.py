#!/usr/bin/env python3
"""Put a .dsk on the card: into the drive, or into one of its flash disc slots.

    tools/dskloader.py disk/lambdaspeak-ai.dsk            into the drive (PSRAM)
    tools/dskloader.py disk/game.dsk --slot 3             into flash disc 3
    tools/dskloader.py --list                             what the slots hold
    tools/dskloader.py --load 3 | --save 3 | --erase 3    drive <-> slot, or delete
    ... [--port /dev/ttyACM1]

The drive is a working copy in PSRAM: it survives a reflash but not a power
cut. The 54 flash slots survive everything, and a slot is put in the drive
with |LOADFLASHDISC,n on the CPC or --load n here. See firmware/flashdisc.c.

Console protocol: DSK + 4-byte LE length + bytes for the drive; LS + slot +
length + label length + label + bytes for a slot; LL, LG, LW, LX for the rest.
Neither upload writes flash while the bytes arrive -- the drive is PSRAM, and a
slot upload goes to a PSRAM staging area and is written to flash afterwards,
a sector at a time, while the card keeps serving the CPC.

**Pacing.** The firmware reads these bytes in the loop that also services the
CPC bus and refills the audio ring, one getchar per pass. The USB CDC buffer is
64 bytes and a loop that stalls drops whatever arrives meanwhile, so this sends
in modest chunks with a gap, exactly as romloader.py learned to.
"""
import argparse, os, re, struct, sys, time

try:
    import serial
except ImportError:
    sys.exit("needs pyserial: pip install pyserial")

CHUNK = 256
GAP   = 0.012          # romloader.py's figure, for the same reason


def read_image(path):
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
    return img, head.decode('latin1')


def stream(p, img):
    sent = 0
    while sent < len(img):
        p.write(img[sent:sent + CHUNK])
        p.flush()
        sent += CHUNK
        time.sleep(GAP)
        if (sent // CHUNK) % 64 == 0:
            print("  %d/%d" % (min(sent, len(img)), len(img)))


def collect(p, secs, until=None):
    t0, out = time.time(), b''
    while time.time() - t0 < secs:
        out += p.read(4096)
        if until and until in out:
            break
    return out.decode('utf-8', 'replace')


def listing(p):
    """The card's own listing, parsed: (summary line, [(slot, span, len, label)])."""
    p.reset_input_buffer()
    p.write(b'LL'); p.flush()
    txt = collect(p, 4.0, b'fd end')
    head, slots = '', []
    gate = ''
    for line in txt.splitlines():
        if line.startswith('fd: ') and 'slots of' in line:
            head = line[4:]
        elif line.startswith('fd: gate:'):
            gate = line[4:]
        m = re.match(r'fd (\d+) (\d+) (\d+) ([0-9a-f]{8}) (\d+) ?(.*)$', line)
        if m:
            slots.append((int(m.group(1)), int(m.group(2)), int(m.group(3)),
                          m.group(6)))
    listing.gate = gate
    return head, slots


def wait_job(p, what):
    """Poll LL until the card's job is idle; print the progress as it goes."""
    last = None
    for _ in range(600):
        head, _ = listing(p)
        m = re.search(r'job (\w+)( \d+ \((\d+)/(\d+)\))?', head)
        st = re.search(r'status (\d+)', head)
        if m and m.group(1) == 'idle':
            code = int(st.group(1)) if st else -1
            print("%s: %s" % (what, 'done' if code == 0 else 'FAILED, status %d' % code))
            return code == 0
        if m and m.group(3) and m.group(3) != last:
            last = m.group(3)
            print("  %s %s/%s sectors compared" % (what, m.group(3), m.group(4)))
        time.sleep(0.5)
    print("%s: still running after five minutes" % what)
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('image', nargs='?')
    ap.add_argument('--slot', type=int, help='store the image in this flash slot (1-54)')
    ap.add_argument('--label', help='name shown in the listing (default: the file name)')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--load', type=int, metavar='N', help='put flash disc N in the drive')
    ap.add_argument('--save', type=int, metavar='N', help='save the drive into slot N (0: its own)')
    ap.add_argument('--erase', type=int, metavar='N', help='delete flash disc N')
    ap.add_argument('--port', default='/dev/ttyACM0')
    # The old form was `dskloader.py image [port]`; keep it working.
    args, extra = ap.parse_known_args()
    if extra and extra[0].startswith('/dev/'):
        args.port = extra[0]

    #  write_timeout: if the card ever stops reading, say so rather than hang.
    p = serial.Serial(args.port, 115200, timeout=0.3, write_timeout=5)
    time.sleep(0.3)
    p.reset_input_buffer()

    if args.list:
        head, slots = listing(p)
        print(head)
        if getattr(listing, 'gate', ''):
            print(listing.gate)
        for n, span, ln, label in slots:
            print("  %2d  %s%6d bytes  %s" % (n, ('(%d slots) ' % span) if span > 1 else '',
                                            ln, label))
        if not slots:
            print("  (no discs in flash)")
        return

    for flag, cmd, what in ((args.load, b'LG', 'load'), (args.save, b'LW', 'save'),
                            (args.erase, b'LX', 'erase')):
        if flag is not None:
            p.write(cmd + bytes([flag & 0xFF])); p.flush()
            reply = collect(p, 1.5, b'\n')
            sys.stdout.write(reply)
            if '-> ok' not in reply:      # also matches "ok -- writing the old disc back first"
                sys.exit(1)
            sys.exit(0 if wait_job(p, what) else 1)

    if not args.image:
        ap.error("an image, or one of --list/--load/--save/--erase")
    img, kind = read_image(args.image)

    if args.slot is None:
        print("%s: %d bytes, %s -> the drive" % (args.image, len(img), kind))
        p.write(b'DSK' + struct.pack('<I', len(img))); p.flush()
        time.sleep(0.05)
        stream(p, img)
        out = collect(p, 4.0)
        sys.stdout.write(out)
        if 'loaded' not in out:
            sys.exit("the card did not report a loaded image")
        return

    label = (args.label or os.path.basename(args.image))[:47].encode('ascii', 'replace')
    print("%s: %d bytes, %s -> flash disc %d (%s)"
          % (args.image, len(img), kind, args.slot, label.decode()))
    p.write(b'LS' + bytes([args.slot & 0xFF]) + struct.pack('<I', len(img))
            + bytes([len(label)]) + label)
    p.flush()
    time.sleep(0.05)
    stream(p, img)
    out = collect(p, 3.0, b'-> ')
    sys.stdout.write(out)
    if '-> ok' not in out:
        sys.exit("the card did not accept it for the slot")
    sys.exit(0 if wait_job(p, 'store') else 1)


main()
