#!/usr/bin/env python3
"""Build a Vortex-format CPC disc (.dsk), blank or with files.  GPL-3.

The Vortex format, as VDOS 1.0/2.0/2.11 define it in their own parameter
block (VDOS 2.0 &C133: 24 00 05 1F 03 B0 00 7F 00 80 00 20 00 02 00 01 09):

  * 80 cylinders, 2 sides, 9 sectors of 512 bytes, ids 1..9
  * logical track t = cylinder t/2, head t%2 (VDOS 2.0 &C8A8/&C8C6)
  * two reserved tracks (9 KB), then 4 KB blocks: DSM 176, so 177 blocks,
    block 0 the directory (128 entries), 176 blocks = 704 KB for files
  * the sector ids carry C = cylinder, H = head (VDOS 2.0 &C7B0 sends them)

BASIC programs go on as plain ASCII with no header, as mkcpcdisk.py does;
the DOS loads a headerless file as ASCII and RUN" handles that.

Checked against VDOS itself on 2026-11-13: VDOS 2.0 on the 464 listed,
loaded and RAN a file put on by this, then SAVEd one; reading the disc back,
its new directory entry and data block sat exactly where this layout puts
them, and nothing else on the disc had changed.

Usage:  mkvortex.py out.dsk [FILE.BAS ...]
        tools/dskloader.py out.dsk          into the card's drive
"""
import os, struct, sys

CYLS, HEADS, SPT, SECSZ = 80, 2, 9, 512
SEC_BASE = 0x01
OFF      = 2                    # reserved logical tracks
BLOCK    = 4096
DIR_BLOCKS = 1                  # 128 entries of 32 bytes
DSM      = 176                  # highest block number
FILLER   = 0xE5
LTRACKS  = CYLS * HEADS


def build(files):
    img = bytearray([FILLER]) * (LTRACKS * SPT * SECSZ)

    def put_block(bno, payload):
        assert bno <= DSM, 'disc full'
        payload = payload.ljust(BLOCK, b'\x1a')
        for k in range(BLOCK // SECSZ):
            ls = bno * (BLOCK // SECSZ) + k        # logical sector after OFF
            t, idx = OFF + ls // SPT, ls % SPT
            o = (t * SPT + idx) * SECSZ
            img[o:o + SECSZ] = payload[k * SECSZ:(k + 1) * SECSZ]

    dirent = bytearray([FILLER]) * (DIR_BLOCKS * BLOCK)
    nb, ne = DIR_BLOCKS, 0
    for path in files:
        raw = open(path, 'rb').read()
        name = os.path.basename(path).upper()
        base, _, ext = name.partition('.')
        if ext in ('BAS', 'TXT'):
            raw = raw.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        assert len(raw) <= 16384, 'one directory extent only (16 KB)'
        blocks = []
        for i in range(0, max(len(raw), 1), BLOCK):
            put_block(nb, raw[i:i + BLOCK]); blocks.append(nb); nb += 1
        recs = (len(raw) + 127) // 128
        e = bytearray(32)
        e[0] = 0
        e[1:9] = base[:8].ljust(8).encode()
        e[9:12] = ext[:3].ljust(3).encode()
        e[12] = 0; e[13] = 0; e[14] = 0
        e[15] = recs
        for i, b in enumerate(blocks): e[16 + i] = b
        dirent[ne * 32:(ne + 1) * 32] = e; ne += 1
    for k in range(DIR_BLOCKS):
        put_block(k, bytes(dirent[k * BLOCK:(k + 1) * BLOCK]))
    return img


def write_dsk(img, path):
    tracksz = 0x100 + SPT * SECSZ
    out = bytearray(0x100)
    out[0:34] = b'MV - CPCEMU Disk-File\r\nDisk-Info\r\n'
    out[0x30] = CYLS
    out[0x31] = HEADS
    struct.pack_into('<H', out, 0x32, tracksz)
    for c in range(CYLS):
        for h in range(HEADS):
            t = c * HEADS + h                      # .dsk order = logical order
            ti = bytearray(0x100)
            ti[0:12] = b'Track-Info\r\n'
            ti[0x10] = c; ti[0x11] = h
            ti[0x14] = 2; ti[0x15] = SPT; ti[0x16] = 0x2A; ti[0x17] = FILLER
            for s in range(SPT):
                o = 0x18 + s * 8
                ti[o:o + 4] = bytes([c, h, SEC_BASE + s, 2])
            out += ti
            out += img[t * SPT * SECSZ:(t + 1) * SPT * SECSZ]
    open(path, 'wb').write(bytes(out))
    return len(out)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    n = write_dsk(build(sys.argv[2:]), sys.argv[1])
    print(f'{sys.argv[1]}: {n} bytes, Vortex 80x2x9x512, {len(sys.argv) - 2} file(s)')
