# Two firmwares: the 464's, and the 664/6128's

The card runs one of two builds of the same firmware, and **which one depends
on the machine it is plugged into**:

| | the 464 build | the 664/6128 build |
|---|---|---|
| for | CPC 464 (no disc drive of its own) | CPC 664 and CPC 6128 (both have one) |
| built with | `cmake -S firmware -B firmware/build` | the same, plus `-DCPC_664_6128=ON`, in `firmware/build-6128` |
| the card's drive | the DDI-1's ports `&FB7E`/`&FB7F` by default, or the Vortex pair (`VX`, `\|VORTEX`) | always the Vortex F1-S/D's pair, `&FBF6`/`&FBF7` |
| ROM 7 | the disc ROM's: Parados or AMSDOS, from a card slot | **never answered** -- it is the machine's own AMSDOS |
| flash discs | 54 slots, `\|LOADFLASHDISC` and the rest | off -- the slots are neither read nor written |
| the drive's disc | a flash disc, or an upload from the PC | an upload from the PC only (`tools/dskloader.py`) |
| settings (`GO`, `VX`, `QS`) | kept in flash | read from what the 464 build kept, never written |
| the drive's responders | lent when the CPC first uses the drive | taken at boot |

Everything else -- speech in every mode, PlayCity, MIDI, the eight ROM slots,
the fast ROM select -- is the same code in both. The console's start-up banner
says which build is running, and on the 664/6128 build `F` says the drive is at
`&FBF6`.

## Why two

The 664 and the 6128 differ from the 464 in exactly the two places the card's
disc emulation lives.

**They have their own disc controller, at `&FB7E`/`&FB7F`.** The 464 build is
the controller at those ports -- that is what makes a 464 without a DDI-1 a
disc machine. In a 664 or 6128 the machine's own uPD765 answers there too, so
on every status read and every data read two chips would drive the CPC's data
bus on the same cycle, bounded only by the card's 100 ohm series resistors:
garbage at best. The 664/6128 build therefore never answers those two ports.
Its drive is a **Vortex F1-S/D at `&FBF6`/`&FBF7`** instead -- the pair the
Vortex controller used on those machines, beside the internal one, and free on
a 664 or 6128. FutureOS drives it as its drive E (`docs/futureos.md`, *On a
6128*), and VDOS 2.11 as its Vortex drive -- both tested with the first rev 3
card on 2026-11-28 ([`disc-emulation.md`](disc-emulation.md), *Which setup
do you have?*).

**Their ROM 7 is the machine's AMSDOS, and it answers whatever ROMDIS says.**
On a 464 the card's disc ROM -- Parados, AMSDOS -- answers as ROM 7, and the
card's ROMDIS keeps the internal ROMs quiet while it does. A 664 or 6128's
AMSDOS does not obey that: tried on a 6128 on 2026-11-06 with Parados in a slot
at 7, the card served Parados's code, no Parados banner appeared, and the
machine came up on its own AMSDOS -- both were driving the data bus. So the
664/6128 build never answers ROM 7, whatever a slot is set to (a slot can keep
7 for when the card goes back into a 464; the fast select's table and the
interrupt path both skip it). `|VORTEX` there gives a DOS ROM the highest free
number from 6 down instead.

**The flash discs stay the 464's.** On a 664 or 6128 the machine's own drive is
the drive, and the card's 54 flash discs, their settings and the disc in the
drive's memory all belong to the 464 setup. The 664/6128 build leaves them
untouched, so the card goes back into the 464 exactly as it left. It still
*reads* the 464's settings for one thing, the fast ROM select (`QS`), which
FutureOS needs on either machine.

**Why not one firmware that finds out which machine it is in?** Because the
card has to be safe from the first instruction. It powers up with the CPC (or
before it, on USB), and the CPC starts its ROM walk -- including the ROM 7 that
must or must not be the card's -- within milliseconds. Nothing the card watches says
"this is a 6128" before that -- it follows I/O cycles and reads of its own
ROMs, not the bytes of the machine's -- and the first disc access on a 6128
*is* the internal controller the card must not answer. Telling the two apart
from the bus would be a new piece of guesswork in the one place a wrong guess
is not survivable. A wrong guess either way costs a
bus fight or a 464 without its disc ROM. So the choice is made when the
firmware is built, and in the 664/6128 build the drive's port is the Vortex
pair from the first instruction -- there is no moment at which it could answer
`&FB7E`.

## Moving the card between machines

**Flash first, then move it.** Plugged into the wrong machine with the wrong
build, the card fights the machine for the data bus as soon as both are on.

464 to 664/6128 -- with the card on the PC's USB and the 464 off:

```
./tools/flash.sh firmware/build-6128/lambdaspeak4.uf2
```

Check the console says the drive is at `&FBF6` (`F`), then move the card. Load
the drive's disc from the PC (`tools/dskloader.py DISC.dsk`; a Vortex disc for
VDOS) -- and keep the card's USB plugged in: the disc lives in the card's
PSRAM, and a 6128 switched off with the USB out takes the card's power with it
and empties the drive. For VDOS, put VDOS 2.11 in a slot at a free number
below 7 (the loader's *ROM slots* tab, CPC off); a disc ROM the card had at 7
for the 464 can stay -- this build never answers 7.

664/6128 back to the 464 -- with the card on USB and the CPC off:

```
./tools/flash.sh firmware/build/lambdaspeak4.uf2
```

The 464 build finds its settings and flash discs as they were, and the ROM
numbers as you last left them: **switch VDOS 2.11 off** if you gave it a
number (it uses BASIC 1.1's variables, so it is no use on a 464), and put back
any slot you renumbered or switched off for the 664/6128. (On 2026-11-28 the
same FutureOS numbers, 1, 3, 4 and 5, served both the 464 and the 6128.)

## What has run where

* **464 build on a 464** -- everything; the regression in
  [`evening-tests.md`](evening-tests.md).
* **664/6128 build on a 6128** -- on the rev 2 prototype 2026-11-06: speech,
  ROMs, PlayCity, everything tried (the machine's own drive as the drive);
  2026-11-17 to 20: the official FutureOS from the card's slots with the card
  as its drive E, reads and writes, and CPC Lisp under FutureOS
  ([`futureos.md`](futureos.md)). On the first rev 3 card 2026-11-28:
  FutureOS with drive E (A, B and E listed, `LISP.64K` loaded from E), VDOS
  2.11 with the card as its Vortex drive (`CAT`, `PLAYCITY`, a `SAVE` read
  back, `|AMSDOS` back to A), and CP/M Plus booted from the 6128's drive A.
* **On a 664** -- 2026-11-28, the first rev 3 card: BASIC 1.1, the 664's own
  drive, the card's ROM, and VDOS 2.11 at ROM 6 with the card as its Vortex
  drive, PlayCity and speech from it included
  ([`disc-emulation.md`](disc-emulation.md), *Which setup do you have?*).
  FutureOS did not start on it: a black screen
  ([`known-issues.md`](known-issues.md)).
* **VDOS 2.11** -- passed on the 664 and on the 6128, both 2026-11-28.
