#!/usr/bin/env python3
"""HxC .hfe floppy images -> .dsk, which is what the card's drive takes.

    tools/hfe2dsk.py GAME_DSK.hfe                  writes GAME.dsk beside it
    tools/hfe2dsk.py *.hfe -d converted/           several, into one folder
    tools/hfe2dsk.py GAME_DSK.hfe -o game.dsk      one, named
    tools/hfe2dsk.py GAME_DSK.hfe --check GAME.DSK compare with a .dsk, write nothing

A Gotek or HxC keeps a disc as the raw MFM cells that pass the head; the card
mounts a .dsk, the sectors (tools/dskloader.py). So this decodes what a 765
would: an A1 A1 A1 sync (the 0x4489 cell pattern, an A1 with one clock
missing), an ID field FE with its CRC, the data field FB or F8 that follows,
and that field's CRC. Sectors go into the .dsk in the order they pass the
head, so the interleave is the disc's own.

The output is always an EXTENDED .dsk, since a track may mix sector sizes.
A sector whose data CRC fails is kept and flagged, ST1/ST2 data error, the
way an image of a real disc carries one -- copy protection reads them on
purpose. An ID field with a bad CRC is dropped, as a 765 would skip it, and
counted. Unformatted tracks at the end are left off.

Only HFE v1 ("HXCPICFE") with ISO/IBM MFM, which is what HxC's own converter
and tools/mkcpcdisk.py write. HFE v3 and FM are refused, not guessed at.

`--check` is how the decoder was proved: Mike's Gotek images decode sector for
sector to the .dsk files they were made from, and so does disk/lambdaspeak-ai.hfe
-- which is how this found that mkcpcdisk.py had been writing every address
mark as 0x4429 instead of 0x4489 (fixed the same day, 2026-11-06).
"""
import argparse, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dskloader                        # check_image: what the card will mount

SYNC = format(0x4489, '016b')           # A1 with the clock between bits 4 and 5 missing
GAP3, FILLER = 0x52, 0xE5               # what CPC FORMAT writes; the .dsk only records them


def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def read_hfe(data):
    """[[side 0 bytes, side 1 bytes?] per track], from an HFE v1 image."""
    if data[:8] == b'HXCHFEV3':
        raise ValueError('HFE v3 -- save it as v1 ("HXCPICFE") with the HxC tool first')
    if data[:8] != b'HXCPICFE':
        raise ValueError('not an HFE image')
    ntracks, nsides, enc = data[9], data[10], data[11]
    if enc != 0:
        raise ValueError('track encoding %d, not ISO/IBM MFM' % enc)
    if nsides not in (1, 2):
        raise ValueError('%d sides' % nsides)
    lut = struct.unpack_from('<H', data, 18)[0] * 512
    tracks = []
    for t in range(ntracks):
        off, length = struct.unpack_from('<HH', data, lut + 4 * t)
        #  The track is stored in 512-byte blocks: 256 bytes of side 0, then
        #  256 of side 1. `length` counts both.
        sides, pos, left = [bytearray(), bytearray()], off * 512, length
        while left > 0:
            n = min(256, left // 2)
            sides[0] += data[pos:pos + n]
            sides[1] += data[pos + 256:pos + 256 + n]
            pos, left = pos + 512, left - 2 * n
        tracks.append(sides[:nsides])
    return tracks


def decode_track(raw):
    """The sectors on one side of one track, in the order they pass the head:
    dicts of C H R N, data (None if no data field was found), data_ok, deleted.
    Also the number of ID fields dropped for a bad CRC."""
    cells = ''.join(format(b, '08b')[::-1] for b in raw)    # HFE is LSB first
    n = len(cells)
    s = cells + cells                   # a field may run across the index

    def byte_at(p):                     # p is a clock cell; data cells are odd
        bits = s[p + 1:p + 16:2]
        return int(bits, 2) if len(bits) == 8 else None

    def read(p, count):
        out = bytearray()
        for i in range(count):
            b = byte_at(p + 16 * i)
            if b is None:
                return None
            out.append(b)
        return bytes(out)

    def marks_from(p):
        """Address marks (position after A1 A1 A1, mark byte) from p on."""
        while True:
            p = s.find(SYNC, p)
            if p < 0:
                return
            if s.startswith(SYNC, p + 16) and s.startswith(SYNC, p + 32):
                yield p + 48, byte_at(p + 48)
                p += 48
            else:
                p += 16

    sectors, bad_id = [], 0
    for q, mark in marks_from(0):
        if q - 48 >= n:                 # past the index: already seen at the start
            break
        if mark != 0xFE:
            continue
        idf = read(q + 16, 6)
        if idf is None:
            continue
        if crc16(b'\xa1\xa1\xa1\xfe' + idf[:4]) != (idf[4] << 8 | idf[5]):
            bad_id += 1
            continue
        C, H, R, N = idf[:4]
        sec = {'C': C, 'H': H, 'R': R, 'N': N, 'data': None, 'data_ok': False,
               'deleted': False}
        #  The data field follows within gap 2 and its sync, ~40 bytes; give
        #  up at 64, past which an A1 belongs to the next sector's ID.
        for q2, dam in marks_from(q + 16 * 7):
            if q2 - q > 16 * 64 or dam == 0xFE:
                break
            if dam in (0xFB, 0xF8):
                size = 128 << N if N < 8 else 0x8000
                body = read(q2 + 16, size + 2)
                if body is not None:
                    sec['data'] = body[:size]
                    sec['data_ok'] = crc16(bytes([0xA1, 0xA1, 0xA1, dam]) + body[:size]) \
                        == (body[size] << 8 | body[size + 1])
                    sec['deleted'] = dam == 0xF8
                break
        sectors.append(sec)
    return sectors, bad_id


def build_edsk(tracks):
    """tracks: [[sectors of side 0, side 1?], ...] -> extended .dsk bytes."""
    nsides = len(tracks[0]) if tracks else 1
    while tracks and not any(tracks[-1]):
        tracks = tracks[:-1]
    blocks = []
    for t, sides in enumerate(tracks):
        for side, secs in enumerate(sides):
            if not secs:
                blocks.append(b'')      # unformatted: size 0 in the table
                continue
            info = bytearray(b'Track-Info\r\n' + bytes(4))
            info += bytes([t, side, 0, 0, secs[0]['N'], len(secs), GAP3, FILLER])
            body = bytearray()
            for x in secs:
                st1 = st2 = 0
                data = x['data']
                if data is None:
                    st1, st2, data = 0x01, 0x01, b''    # no data address mark
                elif not x['data_ok']:
                    st1, st2 = 0x20, 0x20               # data error, in the data field
                if x['deleted']:
                    st2 |= 0x40
                info += bytes([x['C'], x['H'], x['R'], x['N'], st1, st2])
                info += struct.pack('<H', len(data))
                body += data
            blk = bytes(info.ljust(256, b'\0')) + bytes(body)
            blocks.append(blk + bytes(-len(blk) % 256))
    hdr = bytearray(b'EXTENDED CPC DSK File\r\nDisk-Info\r\n')
    hdr += b'hfe2dsk'.ljust(14) + bytes([len(tracks), nsides, 0, 0])
    hdr += bytes(len(b) // 256 for b in blocks)
    return bytes(hdr.ljust(256, b'\0')) + b''.join(blocks)


def dsk_sectors(img):
    """{(track, side, R): data} of a standard or extended .dsk."""
    ext = img[:8] == b'EXTENDED'
    nt, ns = img[0x30], img[0x31]
    out, pos = {}, 0x100
    for i in range(nt * ns):
        size = img[0x34 + i] * 256 if ext else struct.unpack_from('<H', img, 0x32)[0]
        t = img[pos:pos + size]
        if size and t[:10] == b'Track-Info':
            dp = pos + 0x100
            for k in range(t[0x15]):
                C, H, R, N, st1, st2, ln = struct.unpack_from('<6BH', t, 0x18 + 8 * k)
                if not ext:
                    ln = 128 << t[0x14]
                out[(t[0x10], t[0x11], R)] = img[dp:dp + ln]
                dp += ln
        pos += size
    return out


def convert(path):
    """(the .dsk bytes, a one-line account of the disc)."""
    tracks, bad_ids, bad_data, nodata = [], 0, 0, 0
    for sides in read_hfe(open(path, 'rb').read()):
        row = []
        for raw in sides:
            secs, bad = decode_track(raw)
            bad_ids += bad
            bad_data += sum(1 for x in secs if x['data'] is not None and not x['data_ok'])
            nodata += sum(1 for x in secs if x['data'] is None)
            row.append(secs)
        tracks.append(row)
    img = build_edsk(tracks)
    shapes = {}
    for sides in tracks:
        for secs in sides:
            shapes[len(secs)] = shapes.get(len(secs), 0) + 1
    shape = ', '.join('%d sectors x %d' % (k, v) for k, v in sorted(shapes.items(), reverse=True))
    if not img[0x30]:
        return img, 'no sectors found -- no 0x4489 address marks, nothing a 765 could read'
    note = '%d tracks x %d side(s) (%s), %d bytes' % (img[0x30], img[0x31], shape, len(img))
    for count, what in ((bad_data, 'data CRC error'), (nodata, 'ID without data'),
                        (bad_ids, 'bad ID dropped')):
        if count:
            note += ', %d %s%s' % (count, what, 's' if count > 1 else '')
    return img, note


def out_name(path, outdir):
    base = os.path.basename(path)
    stem = base[:-4] if base.lower().endswith('.hfe') else base
    if stem.lower().endswith('_dsk'):   # HxC names a converted X.DSK "X_DSK.hfe"
        stem = stem[:-4]
    return os.path.join(outdir or os.path.dirname(path) or '.', stem + '.dsk')


def main(argv=None):
    ap = argparse.ArgumentParser(description='HxC .hfe images to .dsk for the card.')
    ap.add_argument('hfe', nargs='+')
    ap.add_argument('-o', '--out', help='the .dsk to write (one input only)')
    ap.add_argument('-d', '--dir', help='folder for the .dsk files (default: beside each .hfe)')
    ap.add_argument('--check', metavar='DSK',
                    help='compare the decoded sectors with this .dsk; write nothing')
    ap.add_argument('--force', action='store_true', help='overwrite an existing .dsk')
    a = ap.parse_args(argv)
    if (a.out or a.check) and len(a.hfe) > 1:
        ap.error('-o and --check take one .hfe')

    failed = 0
    for path in a.hfe:
        try:
            img, note = convert(path)
        except (OSError, ValueError, IndexError, struct.error) as e:
            print('%s: %s' % (path, e))
            failed += 1
            continue
        if a.check:
            ref = open(a.check, 'rb').read()
            mine, theirs = dsk_sectors(img), dsk_sectors(ref)
            same = sum(1 for k in theirs if mine.get(k) == theirs[k])
            differ = sorted(k for k in theirs if k in mine and mine[k] != theirs[k])
            missing = sorted(k for k in theirs if k not in mine)
            extra = sorted(k for k in mine if k not in theirs)
            print('%s: %s' % (os.path.basename(path), note))
            print('  vs %s: %d of %d sectors identical' % (
                os.path.basename(a.check), same, len(theirs)))
            for what, keys in (('differ', differ), ('missing', missing), ('extra', extra)):
                if keys:
                    print('  %d %s, first: track %d side %d sector &%02X' % ((len(keys), what) + keys[0]))
            if differ or missing or extra or not theirs:
                failed += 1
            continue
        dst = a.out or out_name(path, a.dir)
        if os.path.exists(dst) and not a.force:
            print('%s: %s exists -- not overwritten (--force)' % (path, dst))
            failed += 1
            continue
        ok, why = dskloader.check_image(img)
        with open(dst, 'wb') as f:
            f.write(img)
        print('%s -> %s: %s%s' % (os.path.basename(path), dst, note,
                                  '' if ok else '  -- the card will not mount it: ' + why))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
