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
"""
import argparse, os, sys, time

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
    a = ap.parse_args()

    names = [n for n in DEFAULT_ORDER
             if os.path.exists(os.path.join(a.dir, n + '.wav'))]
    for f in sorted(os.listdir(a.dir)):
        stem, ext = os.path.splitext(f)
        if ext.lower() in ('.wav', '.raw', '.pcm') and stem not in names:
            names.append(stem)
    if not names:
        raise SystemExit(f"no samples in {a.dir}")

    kit, page = [], 1
    for n in names:
        path = next(os.path.join(a.dir, n + e)
                    for e in ('.wav', '.raw', '.pcm')
                    if os.path.exists(os.path.join(a.dir, n + e)))
        raw = open(path, 'rb').read()
        if raw[:4] == b'RIFF':          # a real WAV: skip to the data chunk
            i = raw.find(b'data')
            raw = raw[i + 8:] if i >= 0 else raw[44:]
        data = raw if a.no_trim else trim(raw, a.guard_ms, a.rate)
        pages = (len(data) + PAGE - 1) // PAGE
        data = data + bytes([127]) * (pages * PAGE - len(data))   # pad with silence
        kit.append((n[:8], page, pages, data))
        page += pages

    used = page - 1
    print(f'{"":2s} {"voice":9s} {"pages":>5s} {"start":>5s} {"ms":>6s}')
    for i, (n, st, pg, d) in enumerate(kit):
        print(f'{i:2d} {n:9s} {pg:5d} {st:5d} {len(d)*1000//a.rate:6d}')
    print(f'\n{used} of {PAGES-1} pages used, {PAGES-1-used} spare '
          f'({used*PAGE} bytes)')
    if used > PAGES - 1:
        raise SystemExit(f'kit is {used-(PAGES-1)} pages too large; '
                         f'try --rate 11025 with the 11 kHz set, or trim it')
    if a.dry_run:
        return

    hdr = bytearray(b'KIT')
    hdr.append(len(kit))
    for n, st, pg, _ in kit:
        hdr += n.encode('ascii', 'replace').ljust(8, b'\0')
        hdr += bytes([st, pg, a.rate & 0xFF, (a.rate >> 8) & 0xFF, a.root])
    blob = b''.join(d for _, _, _, d in kit)

    dev = a.port or find_card()
    import serial
    print(f'\nuploading {len(blob)} bytes to {dev} ...')
    with serial.Serial(dev, 115200, timeout=2) as s:
        time.sleep(0.3)
        s.reset_input_buffer()
        s.write(hdr); s.flush()
        time.sleep(0.2)
        t0 = time.time()
        for i in range(0, len(blob), 1024):
            s.write(blob[i:i+1024]); s.flush()
        s.write(b'\n'); s.flush()
        print(f'sent in {time.time()-t0:.1f} s')
        t0 = time.time()
        while time.time() - t0 < 25:
            line = s.readline().decode('utf-8', 'replace').rstrip()
            if line:
                print('  ' + line)
            if 'table saved' in line or 'stalled' in line:
                t0 = time.time() - 23


if __name__ == '__main__':
    main()
