#!/usr/bin/env python3
"""Put a .dsk on the card: into the drive, or into one of its flash disc slots.

    tools/dskloader.py disk/lambdaspeak-ai.dsk            into the drive (PSRAM)
    tools/dskloader.py disk/game.dsk --slot 3             into flash disc 3
    tools/dskloader.py --list                             what the slots hold
    tools/dskloader.py --load 3 | --save 3 | --erase 3    drive <-> slot, or delete
    tools/dskloader.py --get 3 [out.dsk]                  flash disc 3 back to the PC
    tools/dskloader.py --get 0 [out.dsk]                  the drive's working copy
    ... [--port /dev/ttyACM1]

The drive is a working copy in PSRAM: it survives a reflash but not a power
cut. The 54 flash slots survive everything, and a slot is put in the drive
with |LOADFLASHDISC,n on the CPC, --load n here, or the "Flash discs" tab of
tools/romloader.py, which uses this file. See firmware/flashdisc.c.

Console protocol: DSK + 4-byte LE length + bytes for the drive; LS + slot +
length + label length + label + bytes for a slot; LR + slot for a disc back
from the card, as hex lines; LL, LG, LW, LX for the rest.
Neither upload writes flash while the bytes arrive -- the drive is PSRAM, and a
slot upload goes to a PSRAM staging area and is written to flash afterwards,
a sector at a time, while the card keeps serving the CPC.

**Pacing.** The firmware reads these bytes in the loop that also services the
CPC bus and refills the audio ring, one getchar per pass. The USB CDC buffer is
64 bytes and a loop that stalls drops whatever arrives meanwhile, so this sends
in modest chunks with a gap, exactly as romloader.py learned to.

**The CPC may be on.** A slot store or a save erases flash, and the card does
that only while the CPC is NOT running code out of one of its ROMs -- an erase
garbles what the CPC fetches from the card. If it is, the job simply waits,
and the listing's gate line says why.
"""
import argparse, os, re, struct, sys, time

try:
    import serial
except ImportError:
    serial = None

CHUNK = 256
GAP   = 0.012          # romloader.py's figure, for the same reason
SLOTS = 54
SLOT_BYTES = 256 * 1024
HDR_BYTES  = 4096

#  What the card's status codes mean -- firmware/flashdisc.h's FD_*.
REASONS = {
    0: 'done', 1: 'busy', 2: 'that slot is empty', 3: 'no such slot',
    4: 'the drive is empty', 5: 'the disc in the drive did not come from a slot',
    6: 'that slot is damaged', 7: 'no room there', 8: 'no flash disc library',
    9: 'too big for the drive', 10: 'ok -- writing the old disc back first',
    -1: 'no answer from the card for 5 s -- it may still finish; --list shows',
    -2: 'still busy after 5 minutes -- it may still finish; --list shows',
}


class Cancelled(Exception):
    """Raised from a progress callback to stop a stream or a wait."""


def sum32(data):
    """The card's checksum: a plain byte sum, as the slot header stores it."""
    return sum(data) & 0xFFFFFFFF


def span_of(length):
    """How many slots an image of this length occupies."""
    return (length + HDR_BYTES + SLOT_BYTES - 1) // SLOT_BYTES


def check_image(img):
    """(True, 'MV - CPC') for a .dsk the card can mount, else (False, why).

    Checked here rather than letting the card refuse it after a 200 KB upload:
    a CPCEMU image starts "MV - CPC", an extended one "EXTENDED"."""
    if len(img) < 0x100:
        return False, 'too small to be a .dsk'
    head = img[:8]
    if head not in (b'MV - CPC', b'EXTENDED'):
        return False, 'does not start with MV - CPC or EXTENDED -- not a .dsk'
    if len(img) > 1024 * 1024:
        return False, 'bigger than the 1 MB the drive can mount'
    return True, head.decode('latin1')


def read_image(path):
    img = open(path, 'rb').read()
    ok, why = check_image(img)
    if not ok:
        sys.exit("%s %s" % (path, why))
    return img, why


def open_card(port):
    if serial is None:
        sys.exit("needs pyserial: pip install pyserial")
    #  write_timeout: if the card ever stops reading, say so rather than hang.
    try:
        p = serial.Serial(port, 115200, timeout=0.3, write_timeout=5)
    except serial.SerialException:
        sys.exit("no card on %s -- is its USB plugged in? (--port picks another)" % port)
    time.sleep(0.3)
    p.reset_input_buffer()
    return p


def stream(p, img, progress=None):
    """Send the bytes, paced. progress(fraction) after every chunk."""
    sent = 0
    while sent < len(img):
        p.write(img[sent:sent + CHUNK])
        p.flush()
        sent += CHUNK
        time.sleep(GAP)
        if progress:
            progress(min(sent, len(img)) / len(img))


def collect(p, secs, until=None):
    t0, out = time.time(), b''
    while time.time() - t0 < secs:
        out += p.read(4096)
        if until and until in out:
            break
    return out.decode('utf-8', 'replace')


def accepted(p, marker, prefix, secs=2.0):
    """(True, text) once the card has printed the line saying it took a
    header -- `-> stage`, `-> psram` -- and is reading the bytes; (False,
    text) if it refused or said nothing.

    The image must not go before this. A refused header leaves the console
    reading the next 200 KB as commands, and a .dsk is full of byte pairs
    that spell them: `LX` and a slot number is an erase. And a card that
    is not listing on the console at all -- reset, or another port -- says
    nothing, which is the case that used to look like a hang."""
    t0, out = time.time(), b''
    while time.time() - t0 < secs:
        out += p.read(256)
        lines = out.split(b'\n')[:-1]          # whole lines only
        if any(marker in l for l in lines):
            return True, out.decode('utf-8', 'replace')
        refused = [l for l in lines if l.startswith(prefix)]
        if refused:                            # its answer, and not that one
            said = refused[0].decode('utf-8', 'replace').strip()
            return False, said if 'nothing' in said else said + ' -- nothing sent'
    return False, 'the card did not answer -- nothing sent (is it on this port?)'


def drain_stream(p):
    """After a stream stopped part way, let the card give up on it: it
    waits 2 s for each byte, then says so. Anything sent meanwhile would be
    taken as image bytes."""
    return collect(p, 3.0, b'stopped')


def listing(p, secs=4.0):
    """The card's LL, parsed into a dict:

        summary   the first line, as printed
        gate      what the card is waiting on before it may erase, as printed
        slots     [{'slot', 'span', 'len', 'sum', 'saves', 'label'}], used only
        drive     the slot in the drive, 0 if none
        changed   it has been written since it was loaded or saved
        empty     the drive holds no disc at all
        job       'idle', 'saving', 'loading' or 'erasing'
        job_slot, job_done, job_total   for a save, how far it has got
        status    the last job's result, a key of REASONS
    """
    p.reset_input_buffer()
    p.write(b'LL'); p.flush()
    txt = collect(p, secs, b'fd end')
    r = {'summary': '', 'gate': '', 'slots': [], 'drive': 0, 'changed': False,
         'empty': True, 'job': '?', 'job_slot': 0, 'job_done': 0,
         'job_total': 0, 'status': -1}
    for line in txt.splitlines():
        if line.startswith('fd: ') and 'slots of' in line:
            head = r['summary'] = line[4:]
            m = re.search(r'drive: ([^;]+);', head)
            d = m.group(1) if m else ''
            r['empty'] = d.startswith('empty')
            m = re.match(r'flash disc (\d+)', d)
            r['drive'] = int(m.group(1)) if m else 0
            r['changed'] = 'changed' in d
            m = re.search(r'job (\w+)(?: (\d+) \((\d+)/(\d+)\))?', head)
            if m:
                r['job'] = m.group(1)
                if m.group(2):
                    r['job_slot'], r['job_done'], r['job_total'] = (
                        int(m.group(2)), int(m.group(3)), int(m.group(4)))
            m = re.search(r'status (\d+)', head)
            if m:
                r['status'] = int(m.group(1))
        elif line.startswith('fd: gate:'):
            r['gate'] = line[4:]
        m = re.match(r'fd (\d+) (\d+) (\d+) ([0-9a-f]{8}) (\d+) ?(.*)$', line)
        if m:
            r['slots'].append({'slot': int(m.group(1)), 'span': int(m.group(2)),
                               'len': int(m.group(3)), 'sum': int(m.group(4), 16),
                               'saves': int(m.group(5)), 'label': m.group(6)})
    return r


def command(p, cmd, n):
    """LG/LW/LX n: the card's one-line reply, e.g. 'fd: G 3 -> ok'."""
    p.reset_input_buffer()
    p.write(cmd + bytes([n & 0xFF])); p.flush()
    return collect(p, 1.5, b'\n').strip()


def wait_job(p, progress=None, limit=300.0, silent=5.0):
    """Poll until the card's job is idle; return its status (0 is success),
    -1 if it has not answered for `silent` seconds, -2 if it is still busy
    after `limit` -- a card that stops answering is not going to finish anything
    we can see. progress(listing) is called with every poll, so a caller can
    show how far a save has got -- or the gate line, if it is not getting
    anywhere -- and can raise Cancelled to stop waiting."""
    t0 = heard = time.time()
    while time.time() - t0 < limit:
        r = listing(p, 2.0)
        if r['job'] != '?':
            heard = time.time()
        elif time.time() - heard > silent:
            return -1
        if progress:
            progress(r)
        if r['job'] == 'idle':
            return r['status']
        time.sleep(0.5)
    return -2


def download(p, slot, progress=None, limit=300.0):
    """A disc back from the card: flash disc `slot`, or 0 for the drive's
    working copy -- the only place a disc the CPC saved to exists until it
    goes back to a slot. Returns (bytes, label, changed); `changed` means the
    CPC wrote to the drive while it was being read, so read it again.

    The card sends `fd: R n len label`, then `fd: x <hex>` lines, then
    `fd: R end <sum> ok|changed`, one line per main-loop pass so the CPC keeps
    its card. Raises IOError with the card's reason if it refuses, and if the
    length or the byte sum do not come out right."""
    p.reset_input_buffer()
    p.write(b'LR' + bytes([slot & 0xFF])); p.flush()
    buf, data, length, label = b'', bytearray(), None, ''
    t0 = last = time.time()
    while time.time() - last < 5.0 and time.time() - t0 < limit:
        chunk = p.read(4096)
        if chunk:
            last = time.time(); buf += chunk
        while b'\n' in buf:
            raw, buf = buf.split(b'\n', 1)
            line = raw.rstrip(b'\r').decode('latin1', 'replace')
            if line.startswith('fd: x ') and length is not None:
                data += bytes.fromhex(line[6:])
                if progress and length:
                    progress(min(1.0, len(data) / length))
            elif line.startswith('fd: R end '):
                f = line.split()
                if length is None or len(data) != length:
                    raise IOError('got %d of %s bytes' % (len(data), length))
                if sum32(data) != int(f[3], 16):
                    raise IOError('the byte sum does not match -- try again')
                return bytes(data), label, f[4] == 'changed'
            elif line.startswith('fd: R ') and ' -> ' in line:
                raise IOError(line.split(' -> ', 1)[1])
            elif line.startswith('fd: R '):
                f = line.split(None, 4)
                length = int(f[3]); label = f[4] if len(f) > 4 else ''
    raise IOError('the card stopped sending' if length is not None
                  else 'no answer -- is this firmware older than LR?')


def upload_slot(p, slot, img, label, progress=None):
    """Store img in a flash slot. Returns the card's reply; on '-> ok' the
    store is running, and wait_job() follows it."""
    label = (label or '')[:47].encode('ascii', 'replace')
    p.reset_input_buffer()
    p.write(b'LS' + bytes([slot & 0xFF]) + struct.pack('<I', len(img))
            + bytes([len(label)]) + label)
    p.flush()
    ok, said = accepted(p, b'-> stage', b'fd:')
    if not ok:
        return said
    try:
        stream(p, img, progress)
    except Cancelled:
        drain_stream(p)
        raise
    return collect(p, 3.0, b'-> ')


def upload_drive(p, img, progress=None):
    """Put img straight in the drive (PSRAM). Returns what the card said."""
    p.reset_input_buffer()
    p.write(b'DSK' + struct.pack('<I', len(img))); p.flush()
    ok, said = accepted(p, b'-> psram', b'dsk:')
    if not ok:
        return said
    try:
        stream(p, img, progress)
    except Cancelled:
        drain_stream(p)
        raise
    return collect(p, 4.0)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('image', nargs='?')
    ap.add_argument('--slot', type=int, help='store the image in this flash slot (1-54)')
    ap.add_argument('--label', help='name shown in the listing (default: the file name)')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--load', type=int, metavar='N', help='put flash disc N in the drive')
    ap.add_argument('--save', type=int, metavar='N', help='save the drive into slot N (0: its own)')
    ap.add_argument('--erase', type=int, metavar='N', help='delete flash disc N')
    ap.add_argument('--get', type=int, metavar='N',
                    help="flash disc N back to the PC (0: the drive's working copy)")
    ap.add_argument('--port', default='/dev/ttyACM0')
    # The old form was `dskloader.py image [port]`; keep it working.
    args, extra = ap.parse_known_args()
    if extra and extra[0].startswith('/dev/'):
        args.port = extra[0]

    p = open_card(args.port)

    def bytes_back(f, last=[-1]):
        k = int(f * 10)
        if k != last[0]:
            last[0] = k
            print('  %d%%' % (k * 10))

    def show(r, last=[None]):
        if r['job'] == 'saving' and r['job_done'] != last[0]:
            last[0] = r['job_done']
            print("  %d/%d sectors compared" % (r['job_done'], r['job_total']))

    if args.list:
        r = listing(p)
        print(r['summary'])
        if r['gate']:
            print(r['gate'])
        for s in r['slots']:
            print("  %2d  %s%6d bytes  %s" % (s['slot'],
                  ('(%d slots) ' % s['span']) if s['span'] > 1 else '',
                  s['len'], s['label']))
        if not r['slots']:
            print("  (no discs in flash)")
        return

    if args.get is not None:
        out = args.image or ('drive.dsk' if args.get == 0 else 'flashdisc-%d.dsk' % args.get)
        try:
            data, label, changed = download(p, args.get, bytes_back)
        except IOError as e:
            sys.exit('get: %s' % e)
        open(out, 'wb').write(data)
        print('%s: %d bytes%s -> %s' % (label or 'disc', len(data),
              ' (the CPC wrote to it meanwhile -- read it again)' if changed else '', out))
        sys.exit(1 if changed else 0)

    for flag, cmd, what in ((args.load, b'LG', 'load'), (args.save, b'LW', 'save'),
                            (args.erase, b'LX', 'erase')):
        if flag is not None:
            reply = command(p, cmd, flag)
            print(reply)
            if '-> ok' not in reply:      # also matches "ok -- writing the old disc back first"
                sys.exit(1)
            code = wait_job(p, show)
            print("%s: %s" % (what, REASONS.get(code, 'FAILED, status %d' % code)))
            sys.exit(0 if code == 0 else 1)

    if not args.image:
        ap.error("an image, or one of --list/--load/--save/--erase")
    img, kind = read_image(args.image)

    def bytes_sent(f, last=[0]):
        k = int(f * 12)
        if k != last[0]:
            last[0] = k
            print("  %d/%d" % (int(f * len(img)), len(img)))

    if args.slot is None:
        print("%s: %d bytes, %s -> the drive" % (args.image, len(img), kind))
        out = upload_drive(p, img, bytes_sent)
        print(out.rstrip('\n'))
        if 'loaded' not in out:
            sys.exit("the card did not report a loaded image")
        return

    label = args.label or os.path.basename(args.image)
    print("%s: %d bytes, %s -> flash disc %d (%s)"
          % (args.image, len(img), kind, args.slot, label[:47]))
    out = upload_slot(p, args.slot, img, label, bytes_sent)
    print(out.rstrip('\n'))
    if '-> ok' not in out:
        sys.exit("the card did not accept it for the slot")
    code = wait_job(p, show)
    print("store: %s" % REASONS.get(code, 'FAILED, status %d' % code))
    sys.exit(0 if code == 0 else 1)


if __name__ == '__main__':
    main()
