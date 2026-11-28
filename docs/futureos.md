# FutureOS beside a LambdaSpeak 4

[FutureOS](https://futureos.de) is TFM's operating system for the CPC, and
it knows a LambdaSpeak III. **Since 2026-11-17 the card runs the official,
unpatched FutureOS from its own ROM slots** -- desktop, drive, clock and
speech -- once the fast ROM select is on (`QS` on the console, remembered),
**and FutureOS can use the card as a Vortex 720K drive, its drive E**
(*The Vortex drive under FutureOS*, below). It was developed on the rev 2
prototype, and ran on the first rev 3 card on 2026-11-27 -- on a 464 with a
real DDI-1 as drive A beside the card's Vortex drive as E.
The gotchas below are what it took, found on Mike's 464 on 2026-11-16 and 17,
first by the cpc-lisp session in MAME and on the card, then measured from the
card's console. Each says what fixed it on the card; `tools/fosroms.py
--card` patches FutureOS around all of them instead, for a card on older
firmware or with `QS` off.

FutureOS is free for non-commercial use. No FutureOS image is kept here, and
the tool carries only the few bytes it checks before it patches.

## Setup: the official FutureOS from the card's slots

* **A 464** with the card on this firmware, `QS` on (`n` on the console
  says "ROM select applied by: PIO + DMA"), `GO` on, the drive at
  `&FB7E`/`&FB7F`, Parados in a slot as ROM 7.
* **A RAM expansion that does `&C3` like a 6128.** The X-MEM has the C3 bug
  and fails; Revaldinho's RAM card in configuration 8 works.
* **FutureOS's four ROMs in four card slots, renumbered as its installer
  does.** The easy way: **`tools/romloader.py`, button `FutureOS...`** --
  pick the installer disc, check the plan it shows, and it does the rest,
  the fast ROM select included. By hand: -- the installer's own output, or `tools/fosroms.py SRCDIR OUTDIR 1 3
  4 5` with no patch flags (byte-equal to it), where SRCDIR is the
  installer `.dsk` itself or a folder holding its `FOSC-A.ROM` ...
  `FOSC-D.ROM` (built for ROMs 10-13; with or without their AMSDOS header). 1, 3, 4, 5 leave 2 for the LSAI ROM and 7
  for Parados; on a 464 ROM A must be 1-7 (gotcha 6). Upload them with
  `tools/romloader.py`, or `|ROMUP`.

Checked 2026-11-17: `|OS` boots its desktop cleanly, DIR is clean (13 of
267,551 status reads starved across the evening, all at the moments the drive
took its responders), the desktop clock is right and steady, and FutureOS
speaks its messages -- "Mission beendet" at END. The regression that evening
passed with `QS` on: Roland in Space (DK'tronics and SSA-1, the SSA-1 race
three power cycles running), World Pool, Ballblazer's protected original,
Batman Forever, CP/M 2.2, PlayCity, and a save to a flash disc.

## The Vortex drive under FutureOS

**Step by step**, on a 464 with the setup above, the Vortex-port VDOS in a
card slot (here slot 7; `tools/vdos_fbf6.py` makes it from VDOS 2.0) and a
Vortex disc in flash (here flash disc 50, made with `tools/mkvortex.py`):

1. At BASIC: `|LOADFLASHDISC,50`, then `|VORTEX,7`. The card's drive moves
   to the Vortex controller's ports, VDOS answers as ROM 7, Parados goes
   silent, and the CPC resets into VDOS (`|DIR` works there too).
2. `|OS`.
3. On the desktop press **SPACE** -- "Medium: A-M?" -- and then **E**.
4. Drive E's directory lists (checked 2026-11-17: `TEST.BAS`, `X.BAS`).
   On the 464, opening, copying and writing files on E have not been tried;
   on a 6128 they have (*On a 6128*, below).
5. Back to normal: at BASIC, `|DDI1,4` (Parados, the Amstrad ports, drive A).

### With a real DDI-1: A and E at once

**Tested on 2026-11-27 on a 464, with a real DDI-1 running Parados and the
first rev 3 card.** Here the DDI-1 is FutureOS's drive A and the card is drive
E, both in one session -- which BASIC cannot do, because the DOS ROMs share
their command names and only one of them owns `CAT`, `LOAD` and `SAVE`
([`disc-emulation.md`](disc-emulation.md), *Which setup do you have?*, B).
FutureOS uses none of them. With the CPC off:

1. FutureOS's four ROMs in card slots as ROMs 1, 3, 4 and 5, the LSAI ROM
   at 2, and **nothing on the card at ROM 7**: the DDI-1's own ROM owns it.
   `QS` on.
2. On the console, `VX` until the drive is at `&FBF6/&FBF7`, and `GO` on. Not
   `|VORTEX`, which would put a DOS at 7 beside the DDI-1's.
3. A Vortex disc in the card's drive (`|LOADFLASHDISC,50` or the loader).
4. Revaldinho's RAM card in configuration 8, the DDI-1 with a disc in, CPC
   on, `|OS`.
5. Drive A is the DDI-1's disc. SPACE on the desktop, then **E**, is the
   card's: `TEST.BAS` and `X.BAS`. Switch between them as often as you like.

The card's log for the session: 557 controller commands on the Vortex pair,
135,369 data bytes served, none starved.

How it works, and what it took:

FutureOS does not use VDOS: its own disc manager drives both controllers
itself, drives A-D on the internal one at `&FB7E` and E-H on the Vortex
F1-S/D's at `&FBF6`. The card is one drive on one of those two port pairs,
so it is either FutureOS's A or its E, never both:

```
|LOADFLASHDISC,50        the Vortex 720K disc
|VORTEX,7                the drive to &FBF6, the Vortex-port VDOS at ROM 7, a reset
|OS
```

E is not among the desktop's drive icons -- the generic FutureOS configures
A and B only -- but **SPACE on the desktop asks "Medium: A-M?"** (ROM D
`&FA31`, the string at `&FD9E`), and that takes any drive letter, icon or
not: press **E**. FutureOS then shows E and F, and E lists flash disc 50's
`TEST.BAS` and `X.BAS` cleanly (F is the second drive on the same
controller, which the card does not have). A and B read garbage meanwhile:
nothing answers `&FB7E` while the card is the Vortex controller.
Checked 2026-11-17 with `QS` on, VDOS 2.0 patched to `&FBF6`
(`tools/vdos_fbf6.py`) in a card slot. `|DDI1,4` goes back to Parados and A.

**Open: FutureOS's own configuration tool.** Konfig OS -- in the TOOLs
expansion ROM, `TOOL-DEU.ROM` on `OS_XROMs_DE_2026-10-28.dsk` -- is where
FutureOS is told which drives exist, so it would put E on the desktop. Its
FutureOS ROM numbers were adjusted with TFM's `-XROM-DE.BAS` (ROM 6), it
went into a card slot as ROM 6, and starting it from the desktop (`R`, the
XROM, then the application) **crashed the CPC into a reset**. Not known yet
whether that is the card or the installation -- FutureOS's notes say XROMs
are to be installed with ROManager, which sets hard-coded ROM numbers. Until
then E is reached through SPACE, "Medium:"; a personalised FutureOS from TFM with
drive E preset would avoid the tool altogether.

Two card-side faults stood in the way, both fixed that evening:

* **`&F8FF` let go of the drive.** `|OS` writes the peripheral reset (ROM A
  `&F5D7`) shortly before ROM C tests each controller ONCE for `&80`
  (`&F95A` internal, `&F965` Vortex) and sets the bits it keeps at `&B96F`.
  The card's reset handed the two lent responders back to speech and lent
  them again, and a test in that gap found nobody there. It now empties
  their FIFOs in place and republishes, keeping the loan.
* **Any access to `&FBFE` or `&FAEE` took the drive away.** They are handed
  back now only in a speech mode that answers them -- `&FAEE` in the SSA-1
  modes, `&FBFE` in the DK'tronics ones -- so FutureOS's DK'tronics probe in
  its Epson mode, or DKSPEECH.ROM's poll fifty times a second, no longer
  costs the next status read. Roland in Space in DK mode still gets the port
  back when it needs it.

## On a 6128

**Checked again 2026-11-28 with the first rev 3 card:** the same four FutureOS
ROMs at 1, 3, 4 and 5, Revaldinho's card in configuration 0 (all four
switches off), `|OS` from BASIC: A, B and E listed, and `LISP.64K` loaded
from E -- 411 controller commands, 137 KB, no data read starved.

**Checked 2026-11-17 on Mike's 6128:** the official FutureOS from the card's
slots, with Revaldinho's card in configuration 0, and the card as FutureOS's
drive E beside the 6128's own drive (a Gotek as A): DIR E lists, and
`LISP.64K` loads from E and runs. CPC Lisp itself, started from FutureOS,
reads its images from A through the 6128's AMSDOS. One earlier load from E
that evening failed quietly -- the desktop came straight back -- and was
not understood: the card was off USB, so its drive log could not be read.

**Writes on E, checked 2026-11-19:** CPC Lisp under FutureOS saved three
files to E through FutureOS (`SQ.LSP`, `LZ.LSP`, `NOTES.LSP`) and loaded
them back, and the drive read back on the PC (`tools/dskloader.py --get 0`)
held `SQ.LSP` byte for byte as saved.

**What FutureOS found in the card, 2026-11-19 and -20.** Every one was the
card's. The "hangs after a few DIRs" and CPC Lisp's "third start fails" were
among them, and very likely the quiet failure above.

* **The seek wait hung on an early read.** FutureOS waits for a SEEK with
  SENSE INTERRUPT STATUS (ROM B `&C0A1`), polling RQM only. A read that came
  before the card had queued the "seek ended" answer took `&00`, and every
  later SIS honestly said "nothing pending": a loop until the next SEEK. A
  write with result bytes unread now drops them and keeps a SIS's interrupt
  pending (`40a1606`).
* **Sectors ran dry in the middle.** FutureOS takes a byte every ~15 us and
  dispatches on the status after each one (ROM B `&FEF0`, `jp (hl)`); `&00`
  goes to `&FE00` -> `&EF7F`, which gives the sector up. Four bytes staged
  per main-loop pass ran out whenever a pass ran long. Sectors and answers
  now go to the data register by DMA, whole (`31b5ba9`).
* **The card's main loop starved.** The select-to-read timer took one
  interrupt per opcode fetch for as long as the selected slot was ours --
  ~330,000 a second under FutureOS, which runs from four of them -- so the
  drive's command was never processed, and the USB console died with it. It
  now disarms at the first upper-ROM read and runs from SRAM (`ae40a31`).
  Found with the hang recorder, below.
* **The status register was empty for ~100 ns on every change.** With the
  main loop running again FutureOS's polls landed there: `&00`, a sector
  given up, and LISP.64K "unexpected end of text". From a not-ready status
  the feeder is now re-aimed without a clear (`2e5c589`).
* **Clock answers wiped by the main loop.** FutureOS sends `&F3` and a clock
  getter 9 us apart, and the main loop's clear of the speech FIFOs could land
  between. That clear is now one step with interrupts off, in SRAM, skipped
  for 50 us after an interrupt's answer and retried after (`2e5c589`,
  `ec8f890`, `06aa6c1`). A rare glitch of the day or month on the desktop
  clock remains -- FutureOS asks for the time constantly -- and is not
  chased further.

Checked on `06aa6c1`, 2026-11-20. On the 6128: 952,414 bytes from E with no
sector lost; LISP.64K three times with `(reset)` between, and again after
Roland in Space, which speaks in SSA-1 and DK mode. On the 464 under
Parados: CAT, SAVE and LOAD, Boulder Dash, Roland in Space SSA-1 and DK, and
World Pool from the flash discs.

**The hang recorder** (console `x`, `firmware/hangrec.c`). An NMI every 100
ms watches a heartbeat at the lowest interrupt priority and the main loop.
Interrupts stuck for 2 s, or the main loop for 3 s while the CPC is on the
bus, and it writes down what it interrupted -- PC, LR, the exception, the
active and pending interrupts, the stack -- and restarts the card by the
watchdog. `x` prints that and the last 16 samples from before the restart.
RAM survives the watchdog, **not the reset button**. A stuck main loop looks
exactly like a dead card from the PC: one byte over USB, then nothing.
`x!` and `x@` hang the card on purpose to test it.

* **The card must run its 664/6128 firmware** (`-DCPC_664_6128=ON`) --
  flashed BEFORE it goes in: the 464 firmware's drive at `&FB7E` and a disc
  ROM at 7 would fight the machine's own controller and AMSDOS. Why, and how
  to move the card back: [`two-firmwares.md`](two-firmwares.md).
* That firmware **is** the Vortex controller, at `&FBF6`, from power-up --
  no `|VORTEX`, no VDOS (FutureOS drives the controller itself; VDOS 2.11
  passed on a 664 on 2026-11-28). It never answers ROM 7.
* It **restores the fast ROM select** from the settings the 464 firmware
  saved (`QS`), reading them and never writing: `QS` typed on a 6128 lasts
  until the card restarts.
* It **takes the drive at boot**, so FutureOS's one test of `&FBF6` at `|OS`
  finds it: on a 6128 nothing else touches the card's drive first.
* It has no flash discs. The drive's disc comes from the PC
  (`tools/dskloader.py DISC.dsk`) into PSRAM, and **is lost when the card
  loses power** -- the 6128 switched off with the card's USB unplugged. Keep
  the USB in, and reload it after a power cut: an empty drive lists nothing.

## On a 664: not yet

**Tried 2026-11-28, and it did not start:** the first rev 3 card in a 664
with Revaldinho's card (switches on, off, off, off), the 664/6128 firmware,
and the official FutureOS in the same four slots as on the 6128, ROMs 1, 3,
4 and 5. The screen stayed black. The card was answering -- it served
FutureOS's walk through every ROM number -- and the same 664 and card then
ran BASIC, VDOS 2.11 and the demo programs, so this looks like a setting of
FutureOS or of the RAM card for the 664 rather than the card. Not looked
into yet.

## Setup: patched, on a ROM board (older firmware)

* **FutureOS's ROMs on a FlashGordon** (PulkoMandy's ROM board), not in the
  card's slots -- see gotcha 1 -- with the card's own ROMs at 1-6 silenced
  (gotcha 5).
* **The ROMs patched with `--card`**, put on the installer disc in place of
  its own: `tools/fosroms.py SRCDIR OUTDIR 1 2 3 4 --card`. The installer's
  own renumbering to 1-4 is byte-equal to this tool's.
* The same RAM expansion as above.

Mike's verdict with that, on 2026-11-17 before the card-side fixes: it works.

## The gotchas

**1. FutureOS's ROMs cannot run from the card's slots.** FutureOS crosses
between its four ROMs through stubs in the `&FF` page -- `ld bc,&DFnn :
out (c),c : jp (hl)` -- identical in all four, so the bytes after the `OUT`
are the same whichever ROM serves them, but the jump target is fetched from
the new ROM about 1.5-2 us after the `OUT`. The card applies a ROM select in
the bus watcher's interrupt, not in hardware: measured on 2026-11-16, 1-3 us
once the interrupt has the word (`d`: `ROM select, us to apply`), plus the
PIO push and the interrupt entry before that, so roughly 2.5-4 us in all.
Until then the card still serves the previous slot, and the jump lands in the
wrong ROM's code: a garbled desktop, then a freeze. MAME switches instantly
and shows a clean desktop with the very same files, so it cannot show this.
The cure on the card's side is a select compare in PIO and DMA, no CPU in the
path -- sketched, not built; until then, a ROM board that switches in
hardware.

*On the card since 2026-11-17: the fast ROM select* -- the select applied by
PIO and DMA about 0.15 us after the `OUT`, with the ROM responder never
stopped ([`rom-emulation.md`](rom-emulation.md), *Selecting a ROM*). `QS`.

**2. FutureOS talks LambdaSpeak III on `&FBEE`.** `|OS` sends `E8 E5 EF EB
81 AF B2`/`B3 E7` at once (ROM A `&F592`), ROM C probes the port at `&F9E4`
(a read of `&20` is an LS3), its clock (ROM A `&DEFD`, `&DF3C`) sends `F3`,
`D5`, `D4 D3 D9 D8 D7 D6` and the setters `DB`/`DA`, and it speaks its system
messages. The card gives LS3's bytes their LS3 meaning, the clock's included
([`ls3-rom-commands.md`](ls3-rom-commands.md)), and it did speak --
"Mission beendet" at END. The run that hung was the one with FutureOS's ROMs
in the card's slots (gotcha 1), so `--no-fbee`, which moves its five
`ld bc,&FBEE` (four in ROM A, one in ROM C) to the unused `&FFEE`, is a
**precaution**: FutureOS then finds no LambdaSpeak. Whether its speech and
clock work through the card has not been tested on its own -- try the ROMs
built with `--no-fbfe --msr-mask` and without `--no-fbee`.

*On the card since 2026-11-17: its clock works*, which it did not before.
FutureOS reads a clock getter with the very next `IN`, 2-3 us after the
`OUT`, having switched LS3's fast getters on (`&E5`); for `&D2`-`&D9` with
the fast getters on, the bus interrupt now answers from a reading the card
keeps up to date in the background, and the clock chip is no longer read
inside the main loop at all -- that 3 ms read had starved every read behind
it, `|BIGCLOCK`'s included ([`ls3-rom-commands.md`](ls3-rom-commands.md)).
Its speech works as it is. `--no-fbee` is not needed.

**3. FutureOS's DK'tronics probe passes, and that costs the drive.** ROM C
`&FA15` probes `&FBFE` -- idle, busy after a write, idle again -- and the
card's DK'tronics emulation answers it, so FutureOS then uses `&FBFE`
between disc commands. Every CPC access to `&FBFE` or `&FAEE` gives the two
read responders the drive borrows back to speech
([`disc-emulation.md`](disc-emulation.md)); the next status read of
`&FB7E` then finds nothing on the bus -- `&78` on Mike's 464 -- until the
main loop claims them again. 16 of the 18 hand-backs since the card's last
boot were made at once in the interrupt, which is what such an access does. `--no-fbfe` moves the one
`&FBFE` access in the four ROMs to `&FFFE`, where neither the floating `&78`
nor MAME's `&FF` passes the probe. With it, the hand-backs went from
climbing to one in a whole session.

*On the card since 2026-11-17:* not fixed as such, and not seen since the
status feeder (gotcha 4) -- one hand-back in a whole FutureOS session, and
DIR clean. `--no-fbfe` remains for older firmware.

**4. FutureOS jumps through the FDC status byte.** ROM B's disc loop is `dec c
: in l,(c) : inc c : jp (hl)` with `H` = `&FE`: the status IS the jump
target -- `&10`/`&30`/`&50`/`&70` wait, `&F0` takes a byte, `&B0` sends one,
`&D0` reads the result. Any value a real uPD765 never shows lands
mid-instruction. The card shows two: a **starved** status read serves `&7E`,
the port's low byte, when the responder's FIFO is empty (`&00` on the Vortex
pair), and a read made before a hand-back is reclaimed sees the floating bus
(gotcha 3). AMSDOS, Parados and VDOS all treat either as "not ready" and
poll again, which is why nothing else ever noticed. FutureOS at `&FE7E`
executes `out (&FBFF),&84` and returns from the read early: a half-read
directory, garbage on screen, no crash -- intermittent, because it depends
on the main loop's timing. **Measured on the card on 2026-11-17, over
everything since its last boot -- most of it FutureOS's disc use: 90,508 of
1,629,577 status reads starved, 5.6 %; 0 of 881,661 data reads.**
`--msr-mask` adds `and &F0` to ROM B's status dispatch (in the zeros at
`&FE23`, reached by `jr` from the four wait entries), so `&7E` and `&78` read
as `&70`, wait. It costs 6 us a wait and 3 us a byte, inside the 32 us of a
double-density byte. The low nibble it drops is the per-drive seek-busy bits,
which cannot be set in an execution or result phase. In MAME with `&7E`/`&78`
injected into every Nth status read, the unpatched DIR broke at N = 37 and
the patched one was clean at 37, 11, 5, 4 and 3.
The same flag makes ROM B's one-shot check for a controller before every DIR
(`&EE3C`, `in a,(c) : cp &80` -- bit 7 clear means "skip it", and then the
directory is never read and old memory shows as its entries) retry for about
2 ms. **ROM C's check at boot (`&F95A`) is the same single read and is not
patched -- there is no room.** A starved read there is about a 1 in 18
chance per boot; what FutureOS then does has not been seen.
The card-side cure would be a DMA channel that keeps the status responder's
FIFO full, which makes a starved status read impossible for every disc ROM --
one channel, no PIO change; not built.

*On the card since 2026-11-17: the status feeder* -- a DMA channel keeps the
status responder's FIFO full while the drive holds its responders, so a
status read cannot find it empty ([`disc-emulation.md`](disc-emulation.md)).
Starved status reads went from 4.6 % to 13 in 267,551. `--msr-mask` is not
needed.

**5. A FlashGordon answers every ROM number from 0 to 31**, whatever its
position holds, and only 0 and 7 can be switched off (DIP). So while it is in,
the card must serve nothing at 1-6 -- the LSAI ROM's slot is silenced (`N`
slot 255; back with its number) -- and the FlashGordon's ROM 0 and ROM 7
switches must stay **off**, because the card's Parados is ROM 7.

**6. On a 464, ROM A must be at 1-7.** The 464's KL ROM WALK initialises only
ROMs 7 down to 1, so a ROM A above 7 is never found and `|OS` does not exist.
(0 is the installer's autostart.)

**7. The installer writes to its own disc.** Installing rewrites the
`FOSC-*`/`FOSP-*` files on the disc with the numbers chosen. If the disc is
in the card's drive as an upload from the PC, those writes live in PSRAM
only: keep them with `|SAVEFLASHDISC,n` or `tools/dskloader.py --get 0`
before the card loses power.
