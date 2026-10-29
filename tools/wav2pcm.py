#!/usr/bin/env python3
"""WAV (or raw) -> a PCM sample file for the card's store.  GPL-3.

The store holds unsigned 8-bit samples, 127 being silence, addressed in pages
of 512 bytes. This writes exactly that, padded to a whole page, behind the
128-byte AMSDOS header a CPC needs to LOAD it -- and prints the two commands
to type, so nobody has to work the page arithmetic out by hand.

    wav2pcm.py in.wav OUT.WAV [--rate 16000] [--page 180]

The output keeps the .WAV extension because that is what LambdaSpeak 1 and 3
called these on their sample discs, and they are not RIFF files either.

On rates: LambdaSpeak 3 read one byte per SPI transaction from a 25LC1024
inside its audio loop, so its PCM path ran flat out at about 16 kHz whatever
`speed` asked for -- see ld_trigger_legacy(). That is why its DR-660 kit and
its sample discs are recorded at 16 kHz, and why 16000 is the default here.
The card's own rate parameter is Hz/125, so 16 kHz is 128.
"""
import sys, os, struct, wave, argparse

# Removed from the standard library in 3.13, and only needed for resampling or
# for a WAV that is not already mono 8-bit -- so it is optional, and a raw
# sample from an LS3 disc converts without it.
try:
    import audioop
except ImportError:                                   # pragma: no cover
    audioop = None

PAGE = 512
SILENCE = 127            # as lambdadrum.h documents it


def read_audio(path):
    """Returns (mono unsigned-8-bit bytes, rate). Accepts RIFF or raw."""
    try:
        with wave.open(path, 'rb') as w:
            ch, width, rate, n = (w.getnchannels(), w.getsampwidth(),
                                  w.getframerate(), w.getnframes())
            frames = w.readframes(n)
    except (wave.Error, EOFError):
        # Raw: a headered file from an LS3 sample disc, or plain bytes.
        raw = open(path, 'rb').read()
        if len(raw) > 128 and raw[18] == 2 and (sum(raw[:67]) & 0xFFFF) == \
           (raw[67] | raw[68] << 8):
            length = raw[64] | raw[65] << 8 | raw[66] << 16
            print(f'  {os.path.basename(path)}: AMSDOS header, '
                  f'{length} bytes of raw 8-bit PCM')
            return raw[128:128 + length], None
        return raw, None

    if (ch > 1 or width != 1) and audioop is None:
        sys.exit('this WAV needs resampling or mixing down, and the audioop '
                 'module is gone from this Python; convert it to mono 8-bit '
                 'first (sox in.wav -c 1 -b 8 -e unsigned out.wav)')
    if ch > 1:
        frames = audioop.tomono(frames, width, 0.5, 0.5)
    if width != 1:
        frames = audioop.lin2lin(frames, width, 1)
        frames = audioop.bias(frames, 1, 128)     # signed 8 -> unsigned 8
    return frames, rate


def amsdos_header(name, length, load=0, ftype=2):
    h = bytearray(128)
    stem, _, ext = name.upper().partition('.')
    h[1:9] = (stem + ' ' * 8)[:8].encode('ascii')
    h[9:12] = (ext + ' ' * 3)[:3].encode('ascii')
    h[18] = ftype
    struct.pack_into('<H', h, 19, length & 0xFFFF)
    struct.pack_into('<H', h, 21, load)
    h[23] = 0xFF                                  # the first (and only) block
    struct.pack_into('<H', h, 24, length & 0xFFFF)
    struct.pack_into('<H', h, 26, 0)              # no entry point
    h[64], h[65], h[66] = length & 0xFF, (length >> 8) & 0xFF, (length >> 16) & 0xFF
    struct.pack_into('<H', h, 67, sum(h[:67]) & 0xFFFF)
    return bytes(h)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('dst')
    ap.add_argument('--rate', type=int, default=16000,
                    help='resample to this rate (default 16000)')
    ap.add_argument('--page', type=int, default=180,
                    help='the store page the demo will upload it to')
    ap.add_argument('--root', type=int, default=60,
                    help='MIDI note it sounds at, for |PCMDEF (default 60, C4)')
    ap.add_argument('--load', type=lambda v: int(v, 0), default=0x4000,
                    help='where a CPC will LOAD it (default &4000)')
    ap.add_argument('--split', type=int, default=0, metavar='PAGES',
                    help='write several files of at most PAGES pages each, '
                         'numbered; keeps each LOAD small enough to sit well '
                         'clear of the ROM workspace')
    a = ap.parse_args()

    pcm, rate = read_audio(a.src)
    if rate and rate != a.rate:
        if audioop is None:
            sys.exit(f'{rate} Hz needs resampling to {a.rate} and the audioop '
                     'module is gone from this Python; resample it first')
        pcm, _ = audioop.ratecv(pcm, 1, 1, rate, a.rate, None)
        print(f'  resampled {rate} -> {a.rate} Hz')
    pcm = bytes(pcm)

    pages = (len(pcm) + PAGE - 1) // PAGE
    if pages > 127:
        print(f'  {pages} pages: one |PCMUP moves at most 127, so this needs '
              f'two calls', file=sys.stderr)
    padded = pcm + bytes([SILENCE]) * (pages * PAGE - len(pcm))

    print(f'  {len(pcm)} bytes -> {pages} pages '
          f'({len(padded)} padded with {SILENCE})')
    print(f'  {len(pcm) / a.rate:.2f} s at {a.rate} Hz, '
          f'rate parameter {a.rate // 125}')
    print()

    #  One LOAD of 34 KB is the thing that goes wrong on a real machine. The
    #  file has to land above HIMEM, so MEMORY drops HIMEM to just below it --
    #  but the ROM workspace every background ROM reserves at init stays where
    #  it is, near the top of RAM, and MEMORY does not move it. A card serving
    #  four ROMs on top of AMSDOS pushes that workspace down far enough that a
    #  34 KB load from &1200 runs into it, and the CPC says "Memory full" on
    #  the LOAD rather than on the MEMORY. Several smaller files load low,
    #  finish well clear of it, and leave BASIC a sane amount of room.
    stem, _, ext = os.path.basename(a.dst).upper().partition('.')
    per = a.split if a.split else pages
    chunks = [(i, padded[i * per * PAGE:(i + 1) * per * PAGE])
              for i in range((pages + per - 1) // per)]
    lines, out = [], os.path.dirname(a.dst)

    print(f'    MEMORY &{a.load - 1:04X}')
    for k, blob in chunks:
        nm = (f'{stem}{k + 1}.{ext}' if len(chunks) > 1
              else f'{stem}.{ext}')[:12]
        open(os.path.join(out, nm) if out else nm, 'wb').write(
            amsdos_header(nm, len(blob), 0) + blob)
        print(f'    LOAD "{nm}",&{a.load:04X}')
        print(f'    |PCMUP,{a.page + k * per},{len(blob) // PAGE},'
              f'&{a.load:04X}')
        lines.append((nm, len(blob)))
    print(f'    |PCMDEF,1,{a.page},{pages},{a.rate // 125},{a.root}')
    print(f'    |PIANO,1')
    print()
    for nm, n in lines:
        print(f'  wrote {nm}  {n} bytes, ends at '
              f'&{a.load + n:04X}')


if __name__ == '__main__':
    main()
