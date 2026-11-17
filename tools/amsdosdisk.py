#!/usr/bin/env python3
"""Read files off an AMSDOS disc image (.dsk), data or system format.  GPL-3.

    tools/amsdosdisk.py DISC.dsk                 list the files
    tools/amsdosdisk.py DISC.dsk OUTDIR NAME...  copy files out, byte for byte

Standard (MV - CPCEMU) and EXTENDED images. The two AMSDOS formats only:

  * data   -- sector ids &C1-&C9, no reserved tracks
  * system -- sector ids &41-&49, two reserved tracks

both 40 tracks, one side, nine 512-byte sectors, 1 KB blocks, a 64-entry
directory in blocks 0-1. A file over 16 KB has one directory entry per
extent, in order; each holds up to 128 records of 128 bytes. A file comes
out exactly as it is stored, so a binary keeps its 128-byte AMSDOS header
(tools/fosroms.py and tools/amsdos.py know what to do with one).

Written for tools/fosroms.py and the FutureOS button of tools/romloader.py,
which take FutureOS's ROM files straight off its installer disc.
"""
import os, struct, sys


def sectors(img):
    """(track, sector id) -> bytes, for side 0."""
    ext = img[:8] == b'EXTENDED'
    if not ext and img[:8] != b'MV - CPC':
        raise ValueError('not a .dsk image')
    ntracks, nsides = img[0x30], img[0x31]
    off, out = 0x100, {}
    for t in range(ntracks * nsides):
        size = img[0x34 + t] * 256 if ext else struct.unpack_from('<H', img, 0x32)[0]
        if size == 0:
            continue
        ti = img[off:off + 0x100]
        if ti[:10] != b'Track-Info':
            raise ValueError(f'track {t}: no Track-Info block')
        p = off + 0x100
        for k in range(ti[0x15]):
            e = ti[0x18 + 8 * k:0x20 + 8 * k]
            ln = struct.unpack_from('<H', e, 6)[0] if ext else 128 << ti[0x14]
            if e[1] == 0:                       # side 0 only
                out[(e[0], e[2])] = img[p:p + ln]
            p += ln
        off += size
    return out


def files(img):
    """{NAME.EXT: bytes} for every file on the disc, user 0-15 alike."""
    sec = sectors(img)
    first = 0xC1 if any(r == 0xC1 for (_, r) in sec) else 0x41
    if first == 0x41 and not any(r == 0x41 for (_, r) in sec):
        raise ValueError('neither the data (&C1) nor the system (&41) format')
    reserved = 0 if first == 0xC1 else 2

    def logical(n):                     # nth 512-byte sector after the reserved tracks
        t, s = divmod(n, 9)
        return sec[(t + reserved, first + s)]

    def block(b):                       # 1 KB blocks
        return logical(2 * b) + logical(2 * b + 1)

    d = block(0) + block(1)
    found = {}
    for e in range(64):
        ent = d[32 * e:32 * e + 32]
        if ent[0] == 0xE5 or ent[0] > 15:
            continue
        name = bytes(c & 0x7F for c in ent[1:9]).decode('latin1').rstrip()
        ext = bytes(c & 0x7F for c in ent[9:12]).decode('latin1').rstrip()
        full = name + ('.' + ext if ext else '.')
        found.setdefault(full, []).append((ent[12] + 32 * ent[14], ent[15],
                                           [b for b in ent[16:32] if b]))
    out = {}
    for full, exts in found.items():
        data = b''
        for _, rc, blocks in sorted(exts):
            data += b''.join(block(b) for b in blocks)[:rc * 128]
        out[full] = data
    return out


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    fs = files(open(sys.argv[1], 'rb').read())
    if len(sys.argv) == 2:
        for name in sorted(fs):
            print(f'{name:14} {len(fs[name]):7}')
        return
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    want = {n.upper() for n in sys.argv[3:]}
    for name, data in fs.items():
        if name.upper() in want or name.upper().rstrip('.') in want:
            open(os.path.join(out, name.rstrip('.')), 'wb').write(data)
            print(f'{name}: {len(data)} bytes')


if __name__ == '__main__':
    main()
