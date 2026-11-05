#!/usr/bin/env python3
"""Upload a LambdaDrum kit to LambdaSpeak AI over USB.

The store is the top 128 KB of flash, numbered in 512-byte pages exactly as
LambdaSpeak 3's 25LC1024 EEPROM was. Page 0 cannot hold samples: 0 is the
protocol's parameter separator, so no parameter byte may be zero.

Samples are headerless unsigned 8-bit PCM with 127 as silence -- which is
already the format the Boss DR-660 kit in the LambdaSpeak 3 tree is stored in,
despite the .wav extension. Nothing needs converting.

Trailing silence is stripped, and that is not cosmetic. The twelve 16 kHz
DR-660 voices need 257 pages raw, against 255 usable -- over by 1 KB. Almost
all of the excess is silence padding the ends: `cymbal` alone carries 12 KB of
it, decayed to within 1 of silence. Stripping it brings the kit to 193 pages
and keeps every voice at its full rate, where dropping a voice or falling back
to the 11 kHz set would have cost something real.

  tools/kitloader.py "/path/to/16khz for cpc"
  tools/kitloader.py --rate 11025 "/path/to/11khz for cpc"

**The CPC must be off.** The card reads a kit in a loop of its own, so it
stops serving the bus for the whole transfer. This checks the bus control
lines first and refuses while the CPC is on (--cpc-on overrides).

The *Drum kit* tab of tools/romloader.py does the same from a window, using
the functions below on its worker thread.
"""
import argparse, os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    from port import find_card
except ImportError:
    def find_card():
        from serial.tools import list_ports
        for p in list_ports.comports():
            if p.vid == 0x2E8A:
                return p.device
        raise SystemExit("no LambdaSpeak card found on USB")

PAGE  = 512
PAGES = 256          # page 0 unusable, so 255 for samples

# The DR-660 order, laid out loudest-and-shortest first so the long cymbals
# land at the top of the store where a truncation would be least surprising.
DEFAULT_ORDER = ['bd', 'snare', 'clap', 'finger', 'hhcl', 'hhop',
                 'lotom', 'lolotom', 'midtom', 'ride', 'crash', 'cymbal']


def trim(data, guard_ms, rate, floor=2):
    """Drop the trailing silence, keeping a short guard so nothing clicks."""
    last = -1
    for i, b in enumerate(data):
        if abs(b - 127) > floor:
            last = i
    if last < 0:
        return data[:PAGE]
    return data[:min(len(data), last + 1 + max(1, rate * guard_ms // 1000))]


def samples_in(folder):
    """[(voice name, path)] -- the DR-660 voices first, in DEFAULT_ORDER, then
    anything else in name order."""
    names = [n for n in DEFAULT_ORDER
             if os.path.exists(os.path.join(folder, n + '.wav'))]
    for f in sorted(os.listdir(folder)):
        stem, ext = os.path.splitext(f)
        if ext.lower() in ('.wav', '.raw', '.pcm') and stem not in names:
            names.append(stem)
    return [(n, next(os.path.join(folder, n + e) for e in ('.wav', '.raw', '.pcm')
                     if os.path.exists(os.path.join(folder, n + e))))
            for n in names]


def build(folder, rate=16000, guard_ms=10, no_trim=False):
    """The kit as it will sit in the store: [(name, start page, pages, bytes)],
    laid out from page 1, each padded with silence to whole pages. Raises
    ValueError for an empty folder or a kit too big for the store."""
    found = samples_in(folder)
    if not found:
        raise ValueError(f'no samples in {folder}')
    kit, page = [], 1
    for n, path in found:
        raw = open(path, 'rb').read()
        if raw[:4] == b'RIFF':          # a real WAV: skip to the data chunk
            i = raw.find(b'data')
            raw = raw[i + 8:] if i >= 0 else raw[44:]
        data = raw if no_trim else trim(raw, guard_ms, rate)
        pages = (len(data) + PAGE - 1) // PAGE
        data = data + bytes([127]) * (pages * PAGE - len(data))   # pad with silence
        kit.append((n[:8], page, pages, data))
        page += pages
    used = page - 1
    if used > PAGES - 1:
        raise ValueError(f'the kit needs {used} pages and the store has '
                         f'{PAGES - 1}: {used - (PAGES - 1)} too many. Try the '
                         f'11 kHz set at 11025, or trim it')
    return kit


def pages_used(kit):
    return sum(pg for _, _, pg, _ in kit)


def table(kit, rate):
    """What the CLI prints and the GUI shows: one line per voice, and the sum."""
    rows = [f'{"":2s} {"voice":9s} {"pages":>5s} {"start":>5s} {"ms":>6s}']
    for i, (n, st, pg, d) in enumerate(kit):
        rows.append(f'{i:2d} {n:9s} {pg:5d} {st:5d} {len(d)*1000//rate:6d}')
    used = pages_used(kit)
    rows.append(f'\n{used} of {PAGES-1} pages used, {PAGES-1-used} spare '
                f'({used*PAGE} bytes)')
    return '\n'.join(rows)


#  ---- talking to the card ------------------------------------------------

def _drain(s, quiet=0.3, limit=4.0):
    """Read until the card has said nothing for `quiet` seconds."""
    out, t0, last = b'', time.time(), time.time()
    while time.time() - t0 < limit:
        got = s.read(4096)
        if got:
            out, last = out + got, time.time()
        elif time.time() - last >= quiet:
            break
    return out.decode('utf-8', 'replace')


def bus_lines(s):
    """(/IORQ, /RD, /WR) as the console's `d` reads them this instant, or None."""
    s.reset_input_buffer()
    s.write(b'd'); s.flush()
    m = re.search(r'control now : /IORQ=(\d) /RD=(\d) /WR=(\d)', _drain(s))
    return tuple(int(g) for g in m.groups()) if m else None


def cpc_is_off(s, gap=0.5):
    """True when the CPC is switched off, judged from its bus control lines.

    A kit upload must not run with the CPC on. drum_kit_receive() reads the
    bytes in a loop of its own, so the main loop -- which serves the CPC's
    ports -- stops for the whole transfer, and the flash erases on the way
    stall the card outright. A CPC running from a card-served ROM goes down
    with it.

    The lines, not the counters. The first version of this compared `d`'s
    I/O and upper-ROM counters a second apart, and passed with the CPC on: a
    CPC idling at Ready touches neither the card's ports nor its ROMs, so
    both stand still exactly as they do when it is off. The control lines
    tell the two apart. Off, the bus is unpowered and /IORQ, /RD and /WR all
    read 0 -- which a running Z80 never shows, because /RD and /WR are never
    low together. On, /WR and /IORQ idle high. Two readings apart, both all
    low, is off."""
    a = bus_lines(s)
    time.sleep(gap)
    b = bus_lines(s)
    return a == (0, 0, 0) and b == (0, 0, 0)


def header(kit, rate, root):
    hdr = bytearray(b'KIT')
    hdr.append(len(kit))
    for n, st, pg, _ in kit:
        hdr += n.encode('ascii', 'replace').ljust(8, b'\0')
        hdr += bytes([st, pg, rate & 0xFF, (rate >> 8) & 0xFF, root])
    return bytes(hdr)


def upload(s, kit, rate, root, progress=None, line=None):
    """Send the kit and return what the card said. `progress` gets 0..1 as the
    bytes go, `line` each line of the card's answer as it arrives."""
    blob = b''.join(d for _, _, _, d in kit)
    s.reset_input_buffer()
    s.write(header(kit, rate, root)); s.flush()
    time.sleep(0.2)
    for i in range(0, len(blob), 1024):
        s.write(blob[i:i+1024]); s.flush()
        if progress:
            progress(min(1.0, (i + 1024) / len(blob)))
    s.write(b'\n'); s.flush()
    said, t0, buf = [], time.time(), b''
    limit = 25.0
    while time.time() - t0 < limit:
        buf += s.read(256)
        while b'\n' in buf:
            raw, buf = buf.split(b'\n', 1)
            text = raw.decode('utf-8', 'replace').rstrip()
            if not text:
                continue
            said.append(text)
            if line:
                line(text)
            if 'table saved' in text or 'stalled' in text or 'spell it' in text:
                limit = time.time() - t0 + 1.5     # the per-voice lines follow
    return '\n'.join(said)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dir', help='directory of raw 8-bit PCM samples')
    ap.add_argument('--rate', type=int, default=16000, help='native rate (Hz)')
    ap.add_argument('--root', type=int, default=60, help='root MIDI note')
    ap.add_argument('--guard-ms', type=int, default=10)
    ap.add_argument('--no-trim', action='store_true')
    ap.add_argument('--port')
    ap.add_argument('--dry-run', action='store_true')
    ap.add_argument('--cpc-on', action='store_true',
                    help='upload even though the CPC looks switched on')
    a = ap.parse_args()

    try:
        kit = build(a.dir, a.rate, a.guard_ms, a.no_trim)
    except ValueError as e:
        raise SystemExit(str(e))
    print(table(kit, a.rate))
    if a.dry_run:
        return

    dev = a.port or find_card()
    import serial
    with serial.Serial(dev, 115200, timeout=0.3) as s:
        time.sleep(0.3)
        if not a.cpc_on and not cpc_is_off(s):
            raise SystemExit('the CPC is on -- switch it off first: receiving a '
                             'kit stops the card serving the bus')
        print(f'\nuploading {pages_used(kit) * PAGE} bytes to {dev} ...')
        upload(s, kit, a.rate, a.root, line=lambda t: print('  ' + t))


if __name__ == '__main__':
    main()
