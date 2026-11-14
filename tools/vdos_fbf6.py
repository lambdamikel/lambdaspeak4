#!/usr/bin/env python3
"""VDOS 2.0 for the 464, moved to the Vortex controller's own ports.  GPL-3.

    tools/vdos_fbf6.py VORTEX20.ROM VDOS20-FBF6.ROM

VDOS 2.0 -- the 464's, from the Vortex F1-S/D -- drives its controller at
&FB7E/&FB7F, the DDI-1's pair, so it cannot share a 464 with a real DDI-1.
It reaches the controller only through four `LD BC,&FB7E` (&C879, &C91B,
&C95D, &C97C; the data port is `INC C` from there), and this changes those
four to &FBF6, where the Vortex F1-S/D sits on a 664/6128 and where VDOS 2.11
puts it. Twelve bytes in, four bytes changed; nothing else in the ROM names
either port (`06 FB` and `0E 7E` elsewhere are the middles of other
instructions, checked by disassembly).

The card then plays the Vortex controller: |VORTEX,slot on the LSAI ROM, or
`VX` on the console. With the card at &FB7E instead this ROM finds no
controller and crashes at boot -- which is why |VORTEX and |DDI1 move the
drive and the DOS ROM together.

Checked 2026-11-13: in MAME with &FBF6/&FBF7 mirrored onto the DDI-1's
controller (all 813 status reads, 294 data reads and 419 writes went through
&FBF6/&FBF7, none to &FB7E), and on the 464 with the card: |DIR, LOAD, SAVE.

The input must be the VDOS 2.0 ROM this was worked out on, by SHA1. VDOS is
public domain (Vortex Computersysteme GmbH, letter of 13 February 1995), but
no ROM image is kept in this repository.
"""
import hashlib, sys

VDOS20_SHA1 = '3de8136f6a9f0847f67eb2d39076349994ebb294'
SITES = (0x0879, 0x091B, 0x095D, 0x097C)        # LD BC,&FB7E: 01 7E FB


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    d = bytearray(open(sys.argv[1], 'rb').read())
    h = hashlib.sha1(d).hexdigest()
    if len(d) != 16384 or h != VDOS20_SHA1:
        sys.exit(f'{sys.argv[1]}: not the VDOS 2.0 this patch is for '
                 f'(sha1 {h}, want {VDOS20_SHA1})')
    for a in SITES:
        assert d[a:a + 3] == b'\x01\x7e\xfb', hex(0xC000 + a)
        d[a + 1] = 0xF6
    open(sys.argv[2], 'wb').write(d)
    print(f'{sys.argv[2]}: VDOS 2.0 at &FBF6/&FBF7, sha1 {hashlib.sha1(d).hexdigest()}')


if __name__ == '__main__':
    main()
