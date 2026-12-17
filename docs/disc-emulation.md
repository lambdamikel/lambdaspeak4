# Disc emulation

The working document. The feasibility study is in
[`board.md`](board.md#disk-emulation-how-feasible) — why it is tractable, the
two tiers, the prior art and the risks. This is what has been *measured*, and
it is the specification the controller was written against.

**Tier 2 was chosen** on 2026-11-02: real uPD765 emulation, with the user's own
AMSDOS or Parados in a ROM slot. Tier 1 — our own disc ROM talking a private
protocol — was rejected because the M4 card already reaches disc images that
way by patching the firmware, so building it again adds nothing. What neither
route gives you is **software that drives the controller directly** instead of
going through AMSDOS, and that is the whole point of emulating one.

## Using it

**It works** (2026-11-03), on a CPC 464 with no disc interface fitted: the
card is the controller and the drive. `CAT`, `LOAD`, `RUN` and `SAVE` work
under AMSDOS 0.5 and under Parados, each served from one of the card's ROM
slots as ROM 7. The drive's disc lives in PSRAM, so the module must be a
PSRAM variant: take the 8 MB one ([`board.md`](board.md)).

### Which setup do you have?

The card's drive can be either of two disc interfaces: an Amstrad **DDI-1**
(its controller at `&FB7E`, for AMSDOS and Parados) or a **Vortex F1-S/D**
(its controller at `&FBF6`, for VDOS). Which one you want depends on your CPC
-- and so does **the card's own firmware**: it has a build for the 464 (the
default) and one for the 664 and 6128, which must be flashed before the card
goes in (C, step 1; [`two-firmwares.md`](two-firmwares.md)).

| your CPC | the card's drive is | its DOS | discs in the card's drive | set it up |
|---|---|---|---|---|
| **464, no disc interface** | the drive, as a DDI-1 (the usual way) | Parados or AMSDOS, on the card, ROM 7 | Amstrad format: the 54 flash discs | **A**: `\|DDI1,<slot>` |
| **464, no disc interface** | the drive, as a Vortex | VDOS 2.0 (patched), on the card, ROM 7 | Vortex format | **A**: `\|VORTEX,<slot>` |
| **464 with a real DDI-1** | a second drive, a Vortex | the DDI-1's own at 7; VDOS (patched) below 7 | Vortex format | **B**, once |
| **664 or 6128** | a second drive, a Vortex | the machine's AMSDOS at 7; VDOS 2.11 below 7 | Vortex format, from the PC | **C**, once |
| **any of them, FutureOS** | drive A at `&FB7E`, drive E at `&FBF6` | none: FutureOS has its own | what FutureOS reads | [`futureos.md`](futureos.md) |

**Three settings have to agree**, and every problem below is one of them out
of step:

1. **Which DOS ROM answers, and at which number.** `|ROMNUM,<slot>,<number>`
   from BASIC (255 switches a slot off), or the loader's *ROM slots* tab.
   A change takes effect at the next reset.
2. **Which port the card's drive sits on**: `&FB7E` (Amstrad) or `&FBF6`
   (Vortex). `VX` on the USB console switches it. The card's 664/6128
   firmware is always `&FBF6`.
3. **The format of the disc in the card's drive**: AMSDOS and Parados read
   Amstrad discs (DATA, SYSTEM, Parados's big formats); VDOS reads the card's
   drive as a Vortex drive, with Vortex sector numbers, so give it Vortex
   discs -- an Amstrad SYSTEM disc gave *Lesefehler*.

**The rule that bites: a DOS at ROM 7 looks for its controller the moment
the CPC starts.** If the card's drive is on the other port, the CPC hangs at
power-up. That is why a 464 with no interface switches with **`|DDI1` and
`|VORTEX`, never with `|ROMNUM` alone**: they set the DOS and the port
together.

**If the CPC hangs at power-up after a change**, switch it off and fix it
from the PC: in the USB terminal ([`console.md`](console.md)) type `VX` to
move the drive to the other port, or switch the DOS slot off in the loader's
*ROM slots* tab. Then switch on again.

**A. A CPC 464 with no disc interface: the card is your drive.**

The usual way, **a DDI-1 with Parados or AMSDOS**:

1. Put Parados or AMSDOS in a card slot with the loader's *ROM slots* tab.
2. From BASIC, `|DDI1,<that slot>` (a command of the card's own ROM, which
   is in a slot by default). It makes the slot ROM 7 and switches off any
   other slot at ROM 7 and a VDOS that `|VORTEX` made the DOS before, moves
   the drive to `&FB7E`, turns the drive on (`GO`: answering reads), and
   resets the CPC. It says `DDI-1: drive at &FB7E, DOS in slot n` and
   `Resetting...`, and the CPC restarts about 1.4 s later.

   The slot is remembered: next time `|DDI1` alone does it. If the ROM in
   that slot has changed since -- re-flashed, or another ROM put there --
   `|DDI1` alone asks `Which slot holds that DOS?` instead, and you name it
   again. **Name the right slot**: it is not checked for a DOS, and whatever
   ROM is there becomes ROM 7 while the real DOS is switched off. Every
   message and how to undo a wrong slot: [`rsx-commands.md`](rsx-commands.md),
   *Flash discs*.
3. `|FLASHDISCS` lists the 54 flash discs, and `|LOADFLASHDISC,n` puts one in
   the drive. `CAT`, `LOAD`, `RUN` and `SAVE` work as on a real DDI-1. The
   rest is under *The card as the drive, step by step*, below.

Or **a Vortex drive with VDOS**:

1. Put VDOS 2.0, patched for the Vortex port, in a card slot:
   `tools/vdos_fbf6.py VORTEX20.ROM VDOS20-FBF6.ROM` makes it. VDOS is public
   domain, but no ROM image is kept in this repository.
2. From BASIC, `|VORTEX,<that slot>`: the slot becomes ROM 7, the DDI-1's DOS
   and anything else at ROM 7 are switched off, the drive moves to `&FBF6`
   and is turned on (`GO`), and the CPC resets.
3. A Vortex disc in the drive (`|LOADFLASHDISC,n`). A Vortex disc is 720K and
   takes three flash slots; `tools/mkvortex.py` makes one.
4. Back to Parados or AMSDOS: `|DDI1`.

Run **games and CPC Lisp the DDI-1 way**: VDOS assumes BASIC
([`known-issues.md`](known-issues.md)).

**B. A CPC 464 with a real DDI-1 (or DDI-3): the card adds a second drive, a
Vortex drive.** The card must not be a second DDI-1 here: two controllers on
the same port drive the data bus on the same cycle. And **never use `|DDI1`
or `|VORTEX` with a real interface fitted**: both put a DOS at ROM 7, beside
the interface's own.

Once, with the CPC off:

1. In the loader's *ROM slots* tab, **switch off any card slot at ROM 7** --
   the interface's own ROM owns 7 -- and put **VDOS 2.0, patched for the
   Vortex port** (as in A), in a free slot at a ROM number **below 7**: 6, if
   it is free.
2. In the USB terminal, `VX` until it says `&FBF6/&FBF7 (Vortex -- for VDOS)`,
   and `GO` until it says `answering reads ON`. Both are remembered.
3. A Vortex disc in the card's drive: `|LOADFLASHDISC,n` or the loader.

Then, under BASIC, **one drive at a time**. VDOS starts after the
interface's own DOS and takes over `CAT`, `LOAD` and `SAVE`, and the command
names the two share -- `|DISC`, `|DIR`, `|A`, `|B` -- so everything goes to the
card's Vortex drive. To switch:

    |ROMNUM,<VDOS slot>,255        then reset the CPC: the DDI-1's drive
    |ROMNUM,<VDOS slot>,6          then reset the CPC: the card's drive

* Run games from the DDI-1 with VDOS switched off.
* **Copy between the two drives through the PC:** the loader's *Flash discs*
  tab saves a disc to the PC and stores one.
* The interface's motor spins along with the card's drive, because both obey
  the same motor port. Harmless.
* **Or keep it simple:** switch the card's drive off (`GO` until `answering
  reads off`, nothing on the card at ROM 7) and use the DDI-1 alone, with
  all of the card's speech, sound and ROMs.

**Back to A: taking the DDI-1 out.** Switch the VDOS you armed at ROM 6
off **first**. `|DDI1` switches off only a VDOS that `|VORTEX` armed, not one
set up by hand in the *ROM slots* tab, and a VDOS left at 6 still looks for
its controller at `&FBF6` every time the CPC starts -- where, after `|DDI1`,
nothing answers.

1. At BASIC, with the DDI-1 still fitted, `|ROMNUM,<VDOS slot>,255` (or
   switch the slot off in the loader's *ROM slots* tab).
2. Switch the CPC off and unplug the DDI-1.
3. Switch on. BASIC starts with nothing at ROM 7, so it is on tape.
4. `|DDI1,<Parados or AMSDOS slot>`. It moves the drive to `&FB7E`, turns it
   on, and resets the CPC: the card is drive A, as in A.

**Both drives at once: FutureOS.** The one-at-a-time rule comes from the DOS
ROMs, and FutureOS uses none of them: it drives both controllers with its own
code, the DDI-1's as drive A and the card's Vortex drive as drive E
([`futureos.md`](futureos.md), *With a real DDI-1: A and E at once*). FutureOS
on a 464 needs a RAM expansion that does `&C3` (Revaldinho's, configuration
8) and its ROMs in the card's slots with `QS` on; VDOS is not needed.

Tested on 2026-11-27 on a 464 with a real DDI-1 running Parados and the first
rev 3 card: one DOS at a time under BASIC as above, and under FutureOS the
DDI-1's disc as A and the card's Vortex disc as E in one session, back and
forth -- the card served 135,369 data bytes and starved none. The details are
under *The Vortex drive*, below.

**C. A CPC 664 or 6128: the card adds a Vortex drive beside the built-in one.**

Once:

1. **Flash the card's 664/6128 firmware before the card goes in**, with the
   CPC off ([`firmware.md`](firmware.md), [`two-firmwares.md`](two-firmwares.md)).
   The card has two builds of its firmware, one for the 464 and one for the
   664 and 6128.
   It never answers the built-in controller's port or ROM 7, its drive is
   always the Vortex one, and it has **no flash disc library**. The card's
   464 firmware must never run in a 664 or 6128.
2. **VDOS 2.11** -- the 664/6128 VDOS, which knows both controllers -- in a
   card slot at a free number **below 7** (6, say), so it starts after the
   machine's own AMSDOS. Or FutureOS, which needs no VDOS.
3. **A Vortex disc in the card's drive, from the PC:** `tools/dskloader.py
   disc.dsk`, or the loader's *A .dsk into the drive only*.
   `disk/lambdaspeak-ai-vortex.dsk` is the demo disc's BASIC programs in that
   format, and `tools/mkvortex.py` builds one from your own files. The disc
   stays in the card's memory until the card loses power.

Then, under BASIC:

* At power-up **VDOS has the card's drive**: `CAT`, `LOAD`, `SAVE`, `|DIR`.
* **`|AMSDOS` hands back to the machine's own drive**, until the next reset.
* **To run a game from the machine's own drive, switch VDOS off first**:
  `|ROMNUM,<its slot>,255` and a reset; back on with `|ROMNUM,<its slot>,6`
  and a reset. Its 50 Hz routine keeps running after `|AMSDOS`, and Roland in
  Space hung with it there ([`known-issues.md`](known-issues.md)).
* **Amstrad-format discs belong in the machine's own drive.** VDOS reads
  the card's drive with Vortex sector numbers (1 to 9): Roland in Space, a
  SYSTEM disc (sectors `&41`-`&49`), gave *Lesefehler* there.
* **`|DSKCOPY`** (or `DSKCOPY` on the Vortex demo disc) writes whatever is in the card's
  drive onto a real disc in the machine's own drive A, track by track and in
  any format: a `.dsk` from the PC onto a real 3" disc
  ([`../disk/README.md`](../disk/README.md), *DSKCOPY*). `|DSKCOPY` needs no
  VDOS; with VDOS off, the copy then plays from the machine's own drive.
* **FutureOS** uses the card's drive as E, beside the machine's own A and B
  ([`futureos.md`](futureos.md)).

Tested on the rev 2 prototype in a 6128 (FutureOS, drive E); on the first rev
3 card in a **6128** on 2026-11-28 (FutureOS with A, B and E, `LISP.64K` from
E; VDOS 2.11 with `CAT`, `PLAYCITY` and a `SAVE` read back; CP/M Plus from the
6128's drive A); and the same day in a **664**: BASIC 1.1 with the 664's own
drive and the card's ROM; VDOS 2.11 at ROM 6 with the card's drive --
`|DIR`, `CAT`, `LOAD`, a `SAVE` read back, then the demo programs from the
Vortex disc, PlayCity and speech among them (1,112 controller commands, 67
KB, not one read unanswered) -- and `|AMSDOS` back to the 3" drive;
`|ROMNUM` switching VDOS off and on; and `DSKCOPY` putting Roland in Space
onto a 3" disc, which then spoke as an SSA-1 and a DK'tronics game with VDOS
off. FutureOS on that 664 did not start ([`known-issues.md`](known-issues.md)).

### The card as the drive, step by step

1. **A disc ROM as ROM 7.** Put AMSDOS or Parados in a ROM slot with the
   loader's *ROM slots* tab, and give it number 7. Only one slot may answer
   to 7; the console's `N<slot><number>` swaps them without re-uploading
   (slot and number are raw bytes, not typed digits -- the loader's tab is
   the easy way).
2. **Discs into flash.** The loader's *Flash discs* tab, or
   `tools/dskloader.py game.dsk --slot 3`. 54 slots of 256 KB: a standard 178K
   disc is one slot, and bigger images run on into the next.
   [`console.md`](console.md), *The loader: ROMs, flash discs and drum kits*,
   describes the tab in full.
   A Gotek or HxC image (`.hfe`) is raw MFM, not sectors: turn it into a
   `.dsk` first with `tools/hfe2dsk.py GAME_DSK.hfe`.
3. **A disc into the drive.** `|LOADFLASHDISC,3` on the CPC, the tab's drive
   line, or `tools/dskloader.py --load 3`. `|FLASHDISCS` lists the slots
   a screen at a time (SPACE for more, ESC stops), and `|ERASEFLASHDISC,3`
   deletes one.
4. **Keep what the CPC writes.** `SAVE` writes to the drive's working copy in
   PSRAM, which survives a reflash or a card reset but **not a power cut**.
   `|FLASHDISC` writes it back to its slot -- only the sectors that changed --
   and loading another disc does that by itself first. After a power cut the
   card reloads the slot the drive held.

The drive's lights are D4 READ and D5 WRITE, and the bytes go past on the LED
bar. Writing flash waits while the CPC is running code out of one of the
card's ROMs (that would corrupt what it fetches), so a save started from the
CPC runs once it is back in BASIC; `|FLASHDISCS` shows how far it has got.

**80-track and double-sided discs** work, for Parados's big formats. The drive
mounts any CPCEMU or extended image up to 1 MB and 85 tracks a side, and the
controller follows the head bit, so side 1 is read from the image's second
side. `sp0256/host/geometry_test` reads every sector of a 40x1, 42x1, 80x1 and
80x2 disc through the controller, and a real 80x2 image (1440 sectors) read
back byte for byte on the host. An 80x2 disc is 760-840 KB and takes three or
four flash slots. The card is one drive: it ignores the drive-select bits, so
drive B answers with drive A's disc -- though ST0 reports the unit and head
the command named, as the real part does (`44` for a read on side 1), and a
result's H is the id's, not the head's.

**Copy protection that an extended image records** is replayed (2026-11-04).
Such an image keeps, per sector, the ST1/ST2 its dumper's controller
reported, and protection checks read exactly those. A sector marked with a
data CRC error or a deleted mark hands over its bytes and then ends the
command on itself with those bits (`40 20 20` for a CRC error); an id with no
data behind it answers at once, with no execution phase; a weak sector
stored as several copies hands out the next copy on every read. The EN bit
is masked off, since nearly every dump records it on good sectors. And an
extended sector of length 0 now means no data, as the format says, unless
the whole track records 0s -- an image older than the field.
`sp0256/host/sector_test` builds one of each in memory. Ballblazer's original
disc is the case that asked for it: its track 20 is sixteen sectors flagged
`ST1 = ST2 = &20`. **On the 464 the same day it loads and plays** from flash
disc 2 -- 127 commands, 73,057 data bytes served, none starved.

**CP/M 2.2 boots from the card** (2026-11-04), with Parados at ROM 7:
Infocom's CP/M release of Zork I -- Amstrad's own CP/M 2.2 system tracks --
starts from `|CPM` and plays. CP/M 2.2's BIOS lives in the disc ROM, so
`|CPM` needs AMSDOS or Parados at 7, and Parados serves it. Two discs that
looked like counter-examples were the discs: `CPM4.DSK` from a 2016
collection has no sector &41 on track 1 (the card answered the BIOS's read
of it with No Data, as a real 765 would), and a CP/M 2.2 disc from the Gotek
stick carries third-party extras -- `RAMDISK.COM`, `CPM62.COM` -- and
crashed mid-result. That crash exposed one card bug: the peripheral reset
after it left four result bytes staged and the status at D0 over an idle
controller. `fdc_bus_reset()` now clears them, and fdcsim checks it.

**GO lends the speech path's ports only while the CPC uses the drive**
(2026-11-04). Answering &FB7E/&FB7F takes two of the speech path's three read
responders, &FAEE and &FBFE, because `pio0` has no fifth state machine. Until
then GO took them for as long as it was on, and GO is on by default -- so the
DK'tronics status port and the Ultimate MIDI Card's "byte waiting" flag at
&FBFE silently stopped answering. Now the bus watcher's interrupt notices the
CPC touching the drive's ports and claims them, and notices it touching &FBFE
or &FAEE and hands them back once the controller is between commands. The
first status read after a switch goes unanswered, and every disc routine
seen so far simply reads again. Console `F` counts the claims and returns.

Measured on the 464 the same day: Ballblazer's loader claimed them once;
`PRINT INP(&FBFE)` then read **120** -- &78, what an unanswered read returns
on this machine -- and handed them back, and the next read was **191**, the
speech path's idle &BF. `F` said `claimed 1 times, given back 1`. &78 has RQM
clear, so a disc routine waits for the real status; to a DK'tronics program
polling &FBFE it reads as ready, and to an Ultimate MIDI Card program as "a
byte waiting" -- one spurious read at a switch, the price of having no fifth
state machine.

**One read, and not two: the hand-back moved into the interrupt
(2026-11-05).** Until then the interrupt only *asked* for the responders
back and the main loop did it, about 22 us later. A DK'tronics detection is
faster than that: read &FBFE, write allophone 0 eleven microseconds later,
read again a microsecond after that, expecting the busy bit. The first read
went unanswered as described, the write's busy byte had no responder to go
into, and the second read went unanswered too -- so Roland in Space and
Alex Higgins' World Pool, run from the drive in DK'tronics mode, both
reported no synthesiser. The interrupt now repoints both responders itself,
when the controller is between commands and the main loop is not feeding
them, and gives each the speech status at once
(`cpc_bus_fdc_return_now()`), so only the very first read after a switch is
spurious. The motor port no longer claims the responders either: switching
the motor needs none, and AMSDOS's motor-off a moment after a load -- which
games run straight into their probe -- was taking &FBFE away again just
before it was read. `F` reports how many hand-backs happened in the
interrupt. Both games speak in DK'tronics mode again.

**On the CPC, 2026-11-04: Batman Forever's one-disc version runs.** It is an
80x2 extended image, 858 KB, stored in flash discs 10-13. Tracks 0-1 are AMSDOS
data format and hold `DISC`; tracks 2-79 have ten 512-byte sectors, ids 01-0A,
and side 1's ids say head 0. `RUN"DISC` starts a loader that moves itself to
&F08F, takes over the interrupt vector, and programs the controller directly:
SEEK, SENSE INT and single-sector READ DATA, with the demo's music running off
interrupts between sectors. The demo plays, loading its parts as it goes. Part
way through, the card had served 330 commands and 128 KB of sectors, all from
side 0 up to track 25. 31 status reads found nothing staged; that answers with
RQM clear, and every loop in this loader just reads again.

**`GO`** -- whether the card answers the controller's reads -- is remembered
in flash and on by default. **The CPC 664 and 6128 have a controller built in**
and must not run with it on: they run the 664/6128 build
(`-DCPC_664_6128=ON`), which compiles the read responders out, refuses `GO`,
turns the flash disc library off and never answers ROM 7. It passed on a
6128 on 2026-11-06, and on a 664 with VDOS 2.11 on 2026-11-28.

The rest of this document is how it was got working, in the order it
happened: the decode, the controller, the bus, the fault that held it up, and
the flash library.

## What is already in place

| | |
|---|---|
| somewhere to put the image | 8 MB of PSRAM, measured on the card |
| somewhere to put the disc ROM | eight 16 KB slots, uploadable over USB |
| room for the port matcher | `pio1` entirely free — 4 state machines, 32 instructions (but no use for a read responder -- see "Putting it on the bus" below) |
| reading the container | `sp0256/src/dsk.c`, tested on 107 real images |

## The decode, measured

Taken in MAME on a `cpc6128` by tapping the whole of `&F000`–`&FFFF` and
recording every I/O address AMSDOS touches during a `CAT`. The method matters
because the documentation and MAME disagree about `A7`, and the card has to
match the machine.

| address | what | accesses | A10 | A8 | A7 | A0 |
|---|---|---:|:---:|:---:|:---:|:---:|
| `&FB7E` read | Main Status Register | 63,851 | 0 | 1 | **0** | 0 |
| `&FB7F` read/write | data register | 2,085 | 0 | 1 | **0** | 1 |
| `&FA7E` write | motor control | 4 | 0 | 0 | 0 | 0 |
| `&F8FF` write | peripheral reset | 1 | 0 | 0 | 1 | 1 |

**`A7` is 0**; MAME is right and the reference documentation is not. So the
matcher is `A10 = 0`, with `A8` choosing controller from motor and `A0`
choosing the data register from the status register.

**Thirty status reads for every data read**, in one directory listing. The
Main Status Register is the hot path by a wide margin, it is one byte, and
serving it is the same shape as the ROM responder that already works.

Motor control takes `01` to start and `00` to stop — four writes for a `CAT`.

## The command set, measured

Captured by tapping `&FB7F` with the MSR alongside each access, so the
`EXM` bit separates command and result bytes from the 512-byte payloads.
Traced over a `CAT`, a `RUN"` and a `SAVE"`.

**Seven commands. That is all AMSDOS uses** — the study guessed nine.

| opcode | command | parameters | result |
|---|---|---|---|
| `03` | SPECIFY | `A1 03` | none |
| `07` | RECALIBRATE | `00` | none, then SENSE INT |
| `0F` | SEEK | `00 cyl` | none, then SENSE INT |
| `08` | SENSE INTERRUPT STATUS | none | `20 00` |
| `4A` | READ ID (MFM) | `00` | `00 00 00` + C H R N |
| `66` | READ DATA (MFM, SK) | 8 bytes | `40 80 00` + C H R N |
| `45` | WRITE DATA (MFM) | 8 bytes | `40 80 00` + C H R N |

The opcodes carry their modifier bits: `0A | MFM`, `06 | MFM | SK`,
`05 | MFM`. Mask with `0x1F` to dispatch.

READ and WRITE DATA take `HD/US, C, H, R, N, EOT, GPL, DTL`, for example
`00 00 00 C1 02 C1 2A FF` — drive 0 head 0, cylinder 0, head 0, record `C1`,
size code 2 (512 bytes), EOT `C1`, gap 3 `2A`, DTL `FF`.

### The one that would have cost a day

**Every READ DATA and WRITE DATA returns `ST0 = 40`, `ST1 = 80`.** All
eighteen reads and all four writes in the trace, without exception.

`ST0` bit 6 is abnormal termination and `ST1` bit 7 is End of Cylinder. That
looks like an error and is not: AMSDOS sets `EOT` equal to `R` so that exactly
one sector is transferred, and a controller that reaches `EOT` terminates with
End of Cylinder by definition. **It is the normal case and AMSDOS expects it.**

An implementation written from the datasheet would return `ST0 = 00` for a
successful read — a status AMSDOS never sees from real hardware. Returning the
"correct" answer would be the bug.

READ ID, by contrast, does terminate normally: `ST0 = 00`, `ST1 = 00`.

### Parados agrees, exactly

Measured 2026-11-02 the same way, on a `cpc464` with a DDI-1 and
**PARADOS V1.1 (1997, Quantum Solutions)** in the ROM box at number 7, where
it displaces the DDI-1's AMSDOS and announces itself at boot. This matters
because Parados is what Michael runs, and a specification taken from AMSDOS
alone would have been an assumption about it.

It is not an assumption. Parados issues **the same seven commands, with the
same opcodes, the same parameters and the same result bytes** — including
`ST0 = 40`, `ST1 = 80` on every one of its eighteen reads and four writes.

The only two differences are cosmetic: it sends SPECIFY twice rather than
once, and its first READ ID on track 0 reports `C3` where AMSDOS reported
`C8` — rotational position at the moment of asking, not a difference in
behaviour.

So the controller can be built to one specification and both disc ROMs are
satisfied.

### A sequence, as it actually runs

    W 03  A1 03              SPECIFY
    W 07  00                 RECALIBRATE drive 0
    W 08                     SENSE INT      -> 20 00   (seek end, cylinder 0)
    W 4A  00                 READ ID        -> 00 00 00  00 00 C8 02
    W 66  00 00 00 C1 02 C1 2A FF           READ DATA
          <512 bytes through &FB7F, EXM set>
                             result         -> 40 80 00  00 00 C1 02

The first sector READ ID reports on track 0 is `C8`, not `C1` — the ids are
reported in the order they pass the head, which is why `dsk.c` does not sort
them.

## The controller

`sp0256/src/upd765.c` implements the seven commands above, plus SENSE DRIVE
STATUS and FORMAT TRACK -- nine -- and nothing else.
It is a pure state machine: bytes in, bytes out, a Main Status Register, and
`dsk.c` underneath for sectors. No PIO, no DMA, no card -- all of that is the
*next* problem, and this one can be finished first. (Since solved: the bus
side is `sp0256/src/fdc.c`, from "Putting it on the bus" below.)

**The End of Cylinder status is derived, not hardcoded.** `finish_sector()`
steps to the next sector until it reaches `EOT`, and terminating at `EOT` is
an End of Cylinder abnormal termination by definition. Because both disc ROMs
set `EOT = R`, that happens after exactly one sector and produces the
`40 80 00` they expect -- without the code ever mentioning it. Writing the
observation in instead would have worked for one sector and broken the moment
anything asked for two.

### Tested by replaying real hardware

`sp0256/host/upd765_test` feeds the captured traces back in: every write is
replayed, every read compared with what the real controller returned, and the
**MSR compared at every single access**. That last one matters most -- a
wrong result byte is obvious, a wrong MSR is what leaves a CPC spinning in a
polling loop forever.

    amsdos-cat-run.txt   5846 lines,  113 cmd/result,  5632 data -- match
    amsdos-save.txt     11672 lines,  224 cmd/result, 11264 data -- match
    parados-save.txt    11674 lines,  227 cmd/result, 11264 data -- match

    53698 comparisons, 0 failures -- every byte agreed

**The image is part of the fixture**, which is why `emu/traces/fixture.dsk`
exists and is never rebuilt: a trace records what the real part returned from
the disk that was in the drive. Pointing the test at the live
`disk/lambdaspeak-ai.dsk` worked until the demo disk was next rebuilt, and
then reported 824 data-byte failures that looked like a broken controller.
The test checks the image's sum and says which it is.

Both write traces replay against a **pristine** copy of the demo disc, which
is a result in itself: the emulation performs the same writes, in the same
order, as the real controller did.

**Six bytes in 53,698 -- two per trace -- are deliberately not compared for
equality** (the test prints them as `rotational`). READ ID's
record number is whichever sector header is passing under the head, so it is
a function of rotation rather than of the disc -- AMSDOS was told `C8` and
Parados `C3` for the same track of the same image. An emulation with no
platter cannot reproduce a particular one and should not pretend to, so the
test requires something stronger instead: the id returned must be a sector
that genuinely exists on the track. Demanding equality there would be testing
MAME's flywheel.

## The error paths, measured

None of these appears in a trace, because a working disc ROM never provokes
them — so without measuring they would have been whatever seemed reasonable.
Two of them were not. Taken with `emu/fdcerr.lua`, which drives the controller
directly rather than through BASIC.

| asked | answer | |
|---|---|---|
| READ DATA, sector not on the track | `40 04 00` + C H R N | ST1 = ND |
| READ DATA, wrong cylinder | `40 04 10` + C H R N | ST2 = **WC** |
| WRITE DATA, sector not there | `40 **01** 00` + C H R N | ST1 = **MA**, not ND |
| SENSE DRIVE STATUS, ready at track 0 | `30` | |
| an invalid command | `80` | |
| RECALIBRATE with no disc, then SENSE INT | `28 00` | SE \| **NR** |
| READ ID with no disc | `48 00 00 00 00 00 00` | IC \| **NR**, ST1 clear |

**The two that were guessed wrong.** A WRITE that cannot find the id reports
*Missing Address Mark*, where a READ reports *No Data* — the same
disappointment in different registers, and the real part really does
distinguish them. And an empty drive is **Not Ready**, not No Data: there is
no disc to be missing a sector from. Both are now assertions in
`upd765_test`.

**One behaviour not reproduced, deliberately.** While searching for a sector
that is not there, the real controller shows `msr = 30` — execution phase,
RQM clear — for the two revolutions it takes to give up. This emulation
answers immediately. A polling CPU cannot tell the difference except by
waiting less, and inventing a delay to be faithful to a flywheel would make
every disc access slower for nothing.

## Putting it on the bus, and the wall it hits

The controller is done; wiring it to the CPC is the next job, and surveying
it first turned up a hard constraint that changes the shape of the work.
(Since done: the card has been the drive on the 464 since 2026-11-03 -- see
"CAT works" below.)

**Writes are free.** `cpc_io_write` already triggers on `/IORQ` and pushes
`{data, address, control}` for every I/O write the CPC makes, whatever the
address — that is how `|HIT` and the LED bar already work. Writes to `&FB7F`
and `&FA7E` need **no new PIO at all**, only a case in the software decode.

**Reads are the problem, and it is a state-machine budget.** A read must be
answered inside the Z80's cycle, so each one is matched in hardware by a
`cpc_io_read` state machine holding its port address in Y. On 2026-11-03:

| PIO | what | state machines |
|---|---|---|
| `pio0` | 3 × `cpc_io_read` (`&FBEE`, `&FAEE`, `&FBFE`) + `rom_read` | **4 of 4** |
| `pio1` | — | 4 free |
| `pio2` | the write watcher | 3 free |

`pio0` is full, and the FDC needs two more responders (`&FB7E` for the Main
Status Register, `&FB7F` for data).

**`pio1` cannot take them.** Every responder drives `D0`–`D7` and the `DIR`
pin of the data buffer, and **a GPIO has exactly one owner** — its function
select names one PIO block. That is already why `rom_read` lives in `pio0`
and why the write watcher could be moved out and these cannot: the watcher
only *reads* pins, and input is not exclusive. So the free state machines in
`pio1` are free for things that never drive the data bus, which a read
responder always does.

Instruction space is not the constraint — `pio0` is full, 32 of 32 since the
read responder's `mov isr, osr` took the last one, but more responders are
more *instances* of a program already loaded, costing none.

### What the main loop can be asked to do, measured

Before writing any of this, the obvious worry was the main loop: it was
running at 13.7 us a pass with PlayCity sounding, against the 10.25 us the
CPC's fastest `in a,(c)` polling loop comes round in, and AMSDOS reads `&FB7E`
**63,851 times for one `CAT`** out of a ROM this card is also serving. So the
loop was profiled per stage on the card, with console `f`. SysTick rather than
`time_us_32()`, because 1 us resolution cannot divide an 11 us pass into six.

With the CPC switched off -- no bus traffic at all, so this is the floor:

| stage | mean us | worst us |
|---|---:|---:|
| console (USB stdio) | **4.01** | **293.32** |
| `cpc_bus_poll` | 6.40 | 42.83 |
| serial + act + greet + drum | 1.06 | 5.35 |
| flash commit + `rom_hw_poll` | 1.13 | 6.95 |
| `ls4_proto` + LEDs | 0.72 | 5.59 |
| `audio_mix_fill` | 1.09 | 51.59 |
| **whole pass** | **14.42** | **358.98** |

**The largest stage was the console.** `getchar_timeout_us(0)` took the stdio
lock and walked the driver list on every pass -- 83,000 times a second, to
notice a key a human pressed. Its comment said "non-blocking, so it costs the
bus nothing", which is how it survived this long. Looking once a millisecond
instead took the pass from 14.42 to **11.92 us**, and the share of passes over
10.25 us from **100% to 4.9%**, with 95% of them now landing in the 8-10 us
bucket. Nothing else in the loop had to change.

(The profiler costs about 2.4 us of the figures above, which is why the
unprofiled mean reads 12.03 us where the profile totals 14.42. Stage *ratios*
are what it is for.)

**But the interesting result is that the budget was never the right question.**
Every pass, on a card that works, was over 10.25 us -- and `rd_starved` is
zero across every hardware test. The reason is in `cpc_bus.c` already, written
down when the vector head's download path was built:

> the FIFO is four deep, the loop comes round about every nine microseconds,
> and a ROM reading in tight machine code empties four bytes in twelve.
> Measured on the vector head's &E9 reply, with the FIFO kept full in
> software, 13 of 42 reads still starved.

A port the loop tops up by hand cannot survive a tight reader at *any*
plausible loop time, and a port backed by DMA does not care what the loop
does. So loop time does not decide whether the FDC works. **What decides it is
whether the CPU is in the per-read path at all**, and for 63,851 status reads
it must not be.

That is an argument for the page responder below rather than a worry about it,
and it settles the one open design question in its favour:

**The responder has to do the RQM handshake itself.** The alternative was to
let the CPU notice a data read from the pushed address and update the table
before the next poll. The worst pass measured here is **358 us** -- with the
CPC off, so it is the card's own floor and not something a quiet bus avoids.
A CPC polling the Main Status Register every 10 us gets round thirty-five
times inside one of those. Thirty-five reads of a stale "ready, take this
byte" is a corrupted sector, not a slow one. So on a read of `&FB7F` the state
machine advances its own pointer and clears RQM in the table without waking
anybody, and the CPU's update is allowed to be late.

### The way out: one responder for a whole page

Matching one address per state machine is what runs it out of them. The ROM
responder already shows the alternative: it serves 16 KB from one state
machine by matching the *region* and using the low address bits as an index,
with DMA fetching the byte.

The same trick applied to I/O: **match `A15..A8` against `&FB`, then use
`A7..A0` to index a 256-byte table** that the CPU keeps current. One state
machine would then answer `&FBEE`, `&FBFE`, `&FB7E`, `&FB7F` and anything
else on that page, with a second for `&FAxx`. Two state machines replacing
three, with room for the FDC and for whatever comes after it.

Reads with side effects still work: the responder pushes the address it
served, exactly as it pushes an event today, so the CPU still learns that a
getter advanced or a data byte was taken.

**This is a rework of hardware-verified code**, and the read path is the one
part of this card where every fault so far has lived. It should be done with
the card on the bench, not blind — so it is written down here and not
started.

## The write half, on real hardware

Done on 2026-11-03, on the 464, with the DDI-1 still fitted and Parados V1.1
in its ROM 7 -- the same configuration `parados-save.txt` was captured from.

**The point of doing it this way round:** the card answers no reads, so the
real controller serves the disc exactly as it always did while the write
watcher sees the same command stream go past. Nothing the machine can observe
changes, so there is no way for this test to break a working disc, and the
command stream can be checked against the capture before anything starts
driving the data bus.

`CAT`, with the demo disk in the drive:

    writes to &FB7F    : 44   of which commands: 8
    reads of &FB7F seen: 2085
    writes to &FA7E    : 4   motor now: off
    phase              : IDLE   msr would be 80
    commands, oldest first (8):
      03 SPECIFY      07 RECALIBRATE  08 SENSE INT    4a READ ID
      66 READ DATA    66 READ DATA    66 READ DATA    66 READ DATA

Two numbers make this a verification rather than an encouraging sign.

**44 is exactly right.** SPECIFY takes 2 parameters, RECALIBRATE 1, SENSE INT
0, READ ID 1, READ DATA 8 -- so that sequence is 3 + 2 + 1 + 2 + 4x9 = 44
writes. Every parameter byte was framed as a parameter and every opcode as an
opcode. READ DATA is the one where this is worth something: eight parameters
means a framing error would show up as a run of nonsense opcodes rather than
as something plausible.

**2085 is the capture's own figure**, from the decode table at the top of this
document, measured in MAME on a `cpc6128`. A real 464 with a real DDI-1 made
the identical number of data-register accesses for the same directory read.
That is independent confirmation of the port decode -- and that the watcher
catches every single one of them.

Four READ DATAs is the two directory blocks, four 512-byte sectors.
`phase: IDLE` at the end says the emulation was still in step when the CPC
finished, rather than having drifted and resynchronised by luck.

### Reads have to be followed even when somebody else answers them

The first attempt at this recorded 50 writes and framed **4** commands from
them, all four being the boot handshake, with 41 bytes unaccounted for. The
cause is structural rather than a decode fault, and it is worth stating
because it applies to any device observed this way: **the controller's state
advances on reads as well as writes.** Parados read SENSE INT's two result
bytes off the real DDI; our copy never had its taken, so it stayed in RESULT
and framed everything after as parameters of a command that had already
finished.

The watcher was already queueing those reads -- its filter matches on address
alone -- and the drain was discarding them with every other I/O read. They
now go through `upd765_read()` with the byte thrown away. The byte is
unusable regardless: the watcher samples D0-D7 at `/IORQ` time, before the
answering card drives the bus.

`&FB7E` is deliberately **not** followed. Reading the Main Status Register has
no side effect, and a `CAT` makes 63,851 of those against a 256-entry queue.
That asymmetry is the only reason this is affordable.

### With a disc in our drive too: every byte accounted for

The run above had a NULL disc, so each READ DATA aborted in our copy as Not
Ready while the real controller streamed its 512 bytes -- only the command
framing ran in step. With `disk/lambdaspeak-ai.dsk` uploaded into PSRAM, the
same `CAT` gives:

    writes to &FB7F    : 50   of which commands: 11
    reads of &FB7F seen: 2087
    phase              : IDLE   msr would be 80
      03 SPECIFY      07 RECALIBRATE  08 SENSE INT    03 SPECIFY
      07 RECALIBRATE  08 SENSE INT    4a READ ID      66 READ DATA
      66 READ DATA    66 READ DATA    66 READ DATA

Eleven commands rather than eight because the machine did the boot handshake
twice -- once at power-on, once for the `CAT`. **Both totals follow from that
list and nothing else:**

| | parameters | result + data |
|---|---:|---:|
| SPECIFY x2 | 2 each | 0 |
| RECALIBRATE x2 | 1 each | 0 |
| SENSE INT x2 | 0 | 2 each |
| READ ID | 1 | 7 |
| READ DATA x4 | 8 each | 7 + **512** each |
| **total** | **50 writes** | **2087 reads** |

The card counted 50 and 2087.

**2048 of those reads are sector data**, which is the part the previous run
could not reach: four sectors of 512 means our copy entered `UPD_EXEC_READ`
and handed over a whole sector each time, in step with the real controller,
rather than aborting. The execution phases work.

A prediction made before the run said 2085, on the assumption of one boot
handshake. The machine did two, which is one more SENSE INT and two more
result bytes. Being wrong by exactly the difference between the assumed and
the actual command list is the useful kind of wrong: the model was right and
the input was guessed.

### What this still does NOT verify

**The bytes themselves.** Our copy handed 512 bytes to nobody -- the CPC took
the real controller's. The watcher samples D0-D7 at `/IORQ` time, before the
answering card drives the bus, so there is nothing to compare against. A
sample taken late in the read cycle would hold the real controller's answer
and make this a byte-for-byte check against real hardware; that means
changing the one PIO program every I/O write goes through, so it is written
down and not done.

What is verified is the protocol: every byte in both directions, in the right
phase, for a whole directory read.

## The read path on the bus: one sector, accepted

2026-11-03, with the DDI-1 removed and Parados in slot 0 as ROM 7. The
controller answers reads by **borrowing two responders** from the speech path
-- `&FAEE` becomes `&FB7E` and `&FBFE` becomes `&FB7F` -- because `pio0` holds
`rom_read` and three `cpc_io_read` instances and every responder must live in
`pio0`, all of them driving `D0`-`D7` and `DIR`, and a GPIO has one owner.

A `CAT` now produces this, read off console `F`:

    &FB7E reads served : 1091   starved: 27          (2.5%)
    &FB7F reads served : 528    starved: 0
    last result        : cmd 66 00 00 00 c1 02 c1 2a ff
                         -> 40 80 00 00 00 c1 02
                         End of Cylinder -- a NORMAL single-sector read

    status we published, in order (value x passes):
      80  90 x3  80  90 x1  80  d0 x2      SPECIFY, RECALIBRATE, SENSE INT
      80  90 x4  d0 x16                    READ ID, seven result bytes
      80  90 x116  f0 x724  50 x1  d0 x9   READ DATA: execution, then result

**528 is exactly one round** -- 2 + 7 + 512 + 7 -- where the run before it did
two. That is the measurement that says Parados *accepted* the sector rather
than retrying it, and the data is right: fed the identical command on the
host, the controller serves `00 41 4c 46 45 41 ... 42 41 53`, user 0,
`ALFEA   BAS`, byte-for-byte the image's track 0 sector C1.

It then issues SPECIFY twice and the machine resets. That is where this stops.
(Superseded: the reset was the RQM fault, fixed 2026-11-03 -- see "CAT works"
below.)

### Seven faults, and what each one taught

Reasoning about what a driver "should" want was wrong every time. What worked
was instrumenting until the card could say what happened, and disassembling
the ROM when it could not.

1. **A four-deep lookahead hung it.** The Main Status Register and the data
   stream come out of one state: queueing a byte means calling
   `upd765_read()`, which advances the phase. Staging SENSE INT's two result
   bytes took the controller to IDLE, so the status said "ready for a
   command" with the bytes unread. 1,467,412 polls, zero data reads.

2. **One byte at a time starved.** The justification was the measured 30:1
   status-to-data ratio -- but that ratio is for SECTOR data. Result bytes
   come in a tight seven-byte loop. READ ID answered correctly and four of
   thirteen reads were still starved, so Parados read `&7F` inside the CHRN
   and concluded the disk used IBM sector numbering, asked for sector `01`,
   and got a legitimate No Data.

3. **The observer double-advanced.** `fdc_bus_read_seen()` follows reads
   somebody ELSE answers. Once we answered them, every read advanced the
   controller twice and SENSE INT's second result byte was retired into
   nowhere. The two paths are mutually exclusive.

4. **The peripheral reset emptied the drive.** `&F8FF` resets the controller;
   it does not eject a floppy. Parados writes it at boot, so READ ID answered
   Not Ready with an image sitting in PSRAM -- every byte right, the question
   wrong.

5. **SENSE INT with nothing pending is an INVALID COMMAND** -- ST0 = `80`, one
   result byte. The ROM drains interrupts the documented way, at `&C948`:

       ld a,&08 / call send / call read / cp &80 / jr nz,back

   We returned `st0_int` and zeroed it, so a second call answered `00 00` and
   the loop had no exit. **No capture contains this**, because MAME's run
   issued SENSE INT once and moved on.

6. **The speech path owned the borrowed responders three different ways**, and
   guarding call sites by hand failed twice. It refilled their FIFOs (six
   loops), cleared them (two bare calls that do not match those loops'
   shape -- `staged / in fifo : 2 / 0`, zero reads served), and finally
   DISABLED one: a mode change turns off whichever machine serves `&FBFE`
   when no DK'tronics mode is selected, and that machine is the data
   register while on loan. The CPC then read it 16,882 times off a bus
   nobody drove -- a screen of garbage. `read SM 3 (port fb7f ON LOAN to the
   FDC): tx=2 [disabled]` named it in one line. The rules now live in
   `clear_read_fifos()` and `set_read_enabled()`, where a call site cannot
   get them wrong.

7. **Never stage across a phase change.** One status is published for
   everything in the FIFO, so everything in it must belong to one phase. The
   512th sector byte and the first result byte were staged together, and the
   whole result phase went out under the execution phase's status -- `f0
   x1214  80 x39151`, no `d0` anywhere, EXM claiming "still sending sector
   data" about bytes that exist because the sector ended.

**And one fix that was not one.** The status FIFO was cut to a single byte on
the theory that a queued copy could go stale and deadlock the byte-sender,
which abandons a write when DIO is set. The theory was wrong -- the clear runs
in the same pass that computes the new value, so no stale byte outlives a
change at any depth. Depth one bought nothing and took starvation from 4% to
**75%**, and the machine got less far. Two things had changed in one go and
the credit went to the wrong one; the actual fix was fault 6's enable guard.

### The harness, and what it found in minutes

Every fault in the bring-up above cost a trip to the bench: build, flash, ask
for the CPC to be switched on, run a `CAT`, read the counters back over USB.
Five minutes a hypothesis, and somebody had to be in the room. Seven faults in
one evening is the point at which that is the thing to fix.

`sp0256/host/fdcsim` compiles **the firmware's own `fdc.c`** -- not a
reimplementation -- against a simulated bus, and drives it with Parados's two
access routines as disassembled from the ROM at `&C95C` and `&C91C`:

    send a byte    poll until RQM; if DIO is set, ABANDON the write
    read bytes     poll until MSR >= C0; take a byte; repeat while CB is set

That second routine reads the execution phase and the result phase in one
loop, which is why a READ DATA in the capture is 512 data bytes followed
immediately by 7 result bytes: CB stays set across both.

It models time, because every fault here was a race. The CPC makes an access
every `ACCESS_US`, the card's loop comes round every `PASS_US`, and an empty
FIFO serves the low byte of the port address exactly as the PIO does. The
whole oracle sequence -- four directory sectors -- runs in milliseconds, and
reported `data reads 2085`, the capture's own figure. (It prints 2600 now:
since 2026-11-04 the run also reads one more sector and resets the
controller three bytes into its result.)

**And it found the fault the bench could not.** Sweeping the two timings:

| | loop refresh only | with the ISR refresh |
|---|---:|---:|
| 32 timing combinations | **11 pass** | **32 pass** |

Refreshed only by `fdc_tick()`, the sequence completes only where a main-loop
pass happens to fall between two CPC accesses. That is why the hardware
behaved differently almost every run, and why it matched the measured 4.9% of
passes over 10.25 us with a 358 us tail.

The cause: **Parados tests CB about 4 us after taking a byte**, well inside
one pass, so a status the loop refreshes is one byte out of date at exactly
the moment that decides the transfer. After the last byte it still says "more
coming" and the CPC waits for a byte that will never arrive. Worse, an
underrun serves `&7E`, which *also* has bit 4 set -- which is why cutting the
status FIFO to one byte made it worse rather than better.

The fix is the trick this card already uses for the speech handshake: refresh
the status **in the bus watcher's interrupt**, the moment a read of `&FB7F` is
seen, because the CPC's next access comes sooner than the loop does. It does
the minimum there -- release the byte, republish the status -- and leaves
staging the next one to the loop, since staging calls into flash.

A dead end worth recording: clearing CB one byte early, so the last byte
carries `C0` instead of `D0`. It cannot work. `level == 1` means one byte is
still waiting, so CB must be *set*; after that byte is taken it must be
*clear*; and both tests can read the same published value. SENSE INT returned
one byte of two. A single CPU-refreshed status cannot serve both reads -- only
being early enough can.

### It is not the ROM, and it may not be the controller

Our own `PARADOS.ROM` -- the image in slot 0, sum `001fca26` -- was run in MAME
on a `cpc464` with a DDI-1 and the ROM box, and captured as
`emu/traces/parados-cat-ourrom.txt`. It does a **clean four-sector CAT**:

    motor 00 / SPECIFY a1 03 / motor 01 / SPECIFY b1 03
    RECALIBRATE / SENSE INT -> 20 00 / READ ID -> ... c3 02
    READ DATA c1 / c2 / c3 / c4, each 512 bytes, each 40 80 00

Identical to the older `cpc6128` capture, and it replays through `upd765.c`
with 4,225 comparisons and no failures. So the ROM behaves the same as the one
the specification was taken from, and the controller answers it correctly.

**What the card does differently is a gap, not a byte.** Its status log opens:

    80 x522978   90 x4   80 x303151   90 x2   80 x15358   d0 x1 ...
                 SPECIFY  ~2.7 seconds  RECALIBRATE

Two command phases before SENSE INT where MAME has three: the **second
SPECIFY never happens**, and in its place is roughly 2.7 seconds of idle. The
write counts agree -- 37 writes for exactly the 11 commands recorded, so one
SPECIFY per round and not a framing artifact.

2.7 seconds of nothing is a timeout, and there is a candidate in the ROM.
`&C992` writes motor-on, installs a timed event, and then spins:

    C992: ld bc,&FA7E / ld a,1 / out (c),a      ; motor on
    C999: ld de,(&BE44) / call &C9CD            ; install a timed event
    C9A0: ld a,(&BE5F) / or a / jr z,C9A0       ; spin until a RAM flag is set

`&BE5F` is set by a **CPC firmware ticker event**, not by anything on the disc
interface. If that event does not fire, Parados waits, eventually gives up,
and carries on down a path that re-does the whole handshake and abandons the
CAT -- which is exactly the shape of what the card does.

If that is the fault then it is **not in the disc emulation at all**: it is in
how our ROM 7 initialises and claims its workspace, which is the ROM-serving
side. Worth testing before any more work on the controller. (Since tested and
ruled out -- see "Ruled out, cleanly" below.)

### The crash is Parados's error exit, not the transfer

Two things are stacked here and they were being treated as one. The sector is
read correctly -- 512 bytes verified against the image, result `40 80 00`,
zero starvation -- and then Parados decides the operation FAILED, takes its
error exit, and the error exit takes the machine down.

The card's `n` report names the second half. With every other ROM silenced so
the offsets map unambiguously to Parados, the last code the CPC fetched was
`&CDAB`-`&CDC0`:

    CDAA: ld a,&0E       ; error code 14 -- and this is the path that ran
    CDAC: or a
    CDAD: jr &CDB9
    CDB9: ld l,(iy+6)
    CDBC: ld h,(iy+7)
    CDBF: ld sp,hl       ; restore SP from its own workspace
    CDC0: ret            ; and return through it

(The first version of this note said error 4, from a decode that was one byte
out of step. The fetched addresses `&CDAB`-`&CDAE` are the `0E` operand, the
`or a` and the `jr` -- so `ld a,&04` at `&CDAF` was jumped over, never run.)

**The unwind is Parados's own and it is sound.** `&CD77` is what stores that
target -- `ld hl,6 / add hl,sp / ld (iy+6),l / ld (iy+7),h` -- so `&CDB9`
restores exactly what was saved. What follows is a `ret` into a caller that
the error path has already abandoned, and the card duly recorded `last numbers
asked for: ... 7 0 7 0 4 38 0 0`. **A ROM select for number 38**, which no
software asks for: by then the CPU was executing rubbish.

**And error 14 is about drive log-in, not about a bad sector.** `(iy+8)` and
`(iy+&2C)` are set to `&FF` together at init (`&CCA0`), and `&CE16` compares a
drive number against both -- they are the logged-in drive numbers, `&FF`
meaning "none". Logging a drive in *is* reading its directory, which is the
four sectors `C1`-`C4`. So Parados abandoned the log-in after the first
sector and then reported the drive as not logged in.

So "it crashes" is two consequences deep. The question is still why a correct
first sector is not followed by a second. (Since answered: RQM was still set
after the last command byte -- see "CAT works" below.)

### Ruled out, cleanly

* **Workspace contention.** The card serves four other background ROMs, each
  claiming firmware workspace at init, and Parados keeps its variables from
  `&BE4C` up -- a good suspect. Console `N<slot><number>` was added to
  renumber a slot without touching its image, every other slot was silenced,
  and the failure is identical with Parados as the only ROM served.
* **The ROM image.** `emu/traces/parados-cat-ourrom.txt` is the exact image
  the card serves, running in MAME, doing a clean four-sector CAT.
* **The data and the protocol.** Verified byte-for-byte on the host, and the
  published status sequence matches the capture.

### The controller is indistinguishable from the real one

`fdcsim`'s trace mode replays a capture's accesses and compares, at every one,
the status this card would be showing against the status the real controller
showed. The captures record the Main Status Register beside each access, which
makes them a per-access oracle for the status and not only for the bytes.

Against `parados-cat-ourrom.txt` -- a full CAT on a `cpc464` with a DDI-1 and
the exact ROM image the card serves:

    2132 accesses compared: 0 status mismatches, 1 byte mismatch
      line 21   byte: real c3, ours c1

**Zero status mismatches**, and the single byte is READ ID's `R` -- the
rotational one this emulation deliberately does not reproduce, because it is a
function of which header is passing under a head we do not have.

**And that difference is provably harmless.** `&C598` is the format decision:

    C598: ld de,&C5CA      ; the DATA-format descriptor
    C59B: cp &C0           ; R's top nibble
    C59D: jr z,&C5A2       ; ...is C0, so DATA
    C5A2: (copy the descriptor into the workspace)

`&C5CA` begins `24 00 b3 00 00 00 c1 09` -- first sector `C1`, nine per track,
a **fixed table**. The sector base is never derived from READ ID's `R`; only
its top nibble is used, and `c1` and `c3` share it.

So the controller answers Parados exactly as the hardware does, and the fault
is in something a capture cannot express: timing, or what else this card does
to the machine while the transfer runs.

### Taking Parados out of it: disk/typein/FDCTEST.BAS

Since the controller's answers are not the problem, the next experiment should
not involve the disc ROM at all. `FDCTEST.BAS` issues READ ID and READ DATA by
hand with `OUT &FB7F` and `INP(&FB7E)`, counts the execution-phase bytes and
prints the result -- 35 lines, typable, and it needs no disc to load because
it is typed in. It lives in `disk/typein/` rather than `disk/src/`, outside the
build's glob: a program for testing the disc controller when `CAT` does not
work would be no use sitting on a disc, and the disc has no room for it
anyway.

It is also **slow**, which is the other half of the point: BASIC makes a bus
access roughly every millisecond, so no race survives it. `fdcsim` at 1 ms per
access completes the whole four-sector sequence with or without the
interrupt-side status refresh, so if the controller is sound this program must
work.

Two outcomes, both decisive:

* **512 bytes and `40 80 00`** -- the controller is proven end to end from the
  CPU's side, and the fault is in Parados's interaction with the card: the ROM
  serving, or timing that only the real driver's speed provokes.
* **It stalls or miscounts** -- then the fault is in the card after all, at a
  speed slow enough to debug comfortably.

(Superseded: the fault was found from the card's side instead -- see "CAT
works" below.)

## CAT works: RQM has to drop the instant a byte is written

**Fixed on 2026-11-03.** A CAT on the 464 with no disc interface fitted, AMSDOS
0.5 served from the card at ROM 7 and the fixture image in PSRAM, lists the
disc. The card's own record of it matches the real controller's exactly:

    SPECIFY  RECALIBRATE  SENSE INT  READ ID  READ C1  READ C2  READ C3  READ C4
    44 writes, 2085 bytes = 2 + 7 + 4 x (512 + 7), last result 40 80 00 00 00 c4 02

-- the same 44 and 2,085 the DDI-3's real controller produced for this CAT.

### The fault

AMSDOS reads a sector like this (`&C6D1`, Parados has the same code):

    C6D2  call &C95C          ; send the LAST command byte
    C6E5  in a,(c)            ; first status poll, about 20 us later
    C6E7  jp p,&C6E5          ;   wait for RQM
    C6EA  and &20             ;   EXM?
    C6EC  jr nz,&C6DF         ;   set: read a sector byte, loop
    C6EE  ret                 ;   clear: the execution phase is over

A real uPD765 has **RQM clear** at that first poll: it drops RQM the moment it
accepts a byte. This card did not, because a write does not reach the
controller when the CPC makes it. The bus watcher's interrupt queues it, the
main loop applies it a pass or two later, and until then the status still says
what it said before the write -- here the command phase's `90`, RQM set, EXM
clear. So AMSDOS took **no** sector bytes, returned, and its caller handed the
whole sector to the result reader (`&C91C`), which reads while CB is set and
stores into a seven-byte buffer at `&BE4C`. 519 bytes later it had gone
through the stack and into screen memory at `&C000`.

That is every symptom at once: the dots on the screen were the sector, the
crash was the `ret` into RAM, and it happened with any disc ROM and any
directory -- an all-`E5` disc too -- right after the first sector, because READ
DATA is the first command with an execution phase. It hit every time on the
card because the 9th byte of a READ DATA is the slowest thing the controller
does (locating the sector: flash code and the image's first PSRAM reads),
inside exactly that window.

**The fix is the hardware's rule.** The watcher's interrupt calls
`fdc_isr_after_data_write()` for every data-register write it queues, which
publishes RQM clear at once; the controller counts the writes it is handed,
and while the two counts differ `published_msr()` reports busy. `fdc_tick()`
computes and publishes the status with interrupts held off for a microsecond,
so a write cannot land between the two and be overwritten by a status that
predates it.

### How it was found: an execution trace from the card's side

Every byte the CPC fetches from one of our ROMs passes through the DMA chain,
so the chain's read address is the Z80's program counter whenever it runs from
that ROM. Console `Y` dumps the last 8,192 of them, interleaved with ROM
selects, gate-array ROM enables, controller writes and interrupt acknowledges
(an `/IORQ` cycle without `/WR` whose address is the interrupted PC); `Z`
re-arms it. It triggers at the end of the first READ DATA result phase and
freezes when the CPC stops fetching from us. It borrows the SRAM of two silent
ROM slots, because the heap is DECtalk's -- a `malloc` of 40 KB made the card
panic, `Out of memory`, rather than return NULL.

The first trace settled it: the whole 8,192-fetch window was one loop,
`&C924-&C93B`, the result reader, then `ret` and an interrupt acknowledge at
PC `&283F` with the lower ROM disabled -- the CPC executing RAM.

### Why nothing caught it before

* **`fdcsim` applied writes instantly** and read READ DATA through the result
  reader, expecting 519 bytes -- it was blessing the failure. It now queues
  writes to the next pass, as the card does, and reads sectors with AMSDOS's
  own loop (`am_read`). Before the fix that fails from 25 us passes; after it,
  every timing passes, out to 100 us.
* **The trace oracle cannot see it.** A capture records the accesses to
  `&FB7F`, not the status polls between them, and the fatal one is a poll.

### What was ruled out on the way, by measurement

* **Starvation**: once the count stopped discarding its own evidence
  (`pio_sm_clear_fifos()` empties the RX FIFO too), 4.4% of status polls
  starved -- a starved `&7E` has RQM clear, so it costs one extra poll.
  That holds for AMSDOS, Parados and VDOS. It does not for FutureOS, which
  jumps through the status byte: [`futureos.md`](futureos.md), gotcha 4
  (5.6% starved under FutureOS on 2026-11-17). **Since then a DMA channel
  feeds the status responder** while the drive holds the loan, so a status
  read cannot find the FIFO empty: 13 of 267,551 starved over Roland, World
  Pool and Ballblazer, all at the moments the loan was taken. A change of
  status still clears the FIFO, with the channel stopped across the clear --
  EN cleared, aborted, and waited for with a bound, because the channel
  re-triggers itself and a plain `dma_channel_abort()` waited for ever in the
  bus interrupt. `d` prints its state.
* **The disc ROM**: AMSDOS 0.5 died exactly like Parados.
* **The directory**: an all-`E5` copy of the fixture died the same way.
* **ROM-select latency**: the select path ran from flash and took 2-30 us to
  apply. It now runs from SRAM end to end (checked from the binary: nothing an
  interrupt handler reaches is in flash, code or data), applies in at most
  2 us, and a re-select of the active ROM is a no-op instead of stopping the
  responder. That was a real hazard and the fix stays, but CAT still crashed
  with it.
* **A stall that was mine**: draining the read events from the interrupt as
  well as the main loop raced them, and produced the one run that sat on `50`
  for 0.84 s. Backed out; staging now trusts the data FIFO's level instead of
  a counter reconciled against those events.

## A disc that survives a power cut: flash discs

The drive's disc is a working copy in PSRAM, which survives a reflash and a
card reset but not a power cut. `firmware/flashdisc.c` keeps up to **54 discs
in flash**, 256 KB a slot, from `0x23E000` up to the LambdaDrum sample table (the settings sector is
the one below, `0x23D000`): a
standard 178K disc (a 190 KB `.dsk`) is one slot, and a bigger image runs on
into the next ones. Each slot is a header sector (magic, length, sum, label)
and then the image.

    |LOADFLASHDISC,n    flash disc n into the drive         console LG<n>
    |SAVEFLASHDISC,n    the drive's disc into slot n        console LW<n>
    |FLASHDISC          back into the slot it came from     console LW 0
    |ERASEFLASHDISC,n   delete flash disc n                 console LX<n>
                                                            console LL, LS<n>..., LR<n>
    tools/dskloader.py game.dsk --slot 3 | --list | --load 3 | --save 0 | --erase 3
    tools/dskloader.py --get 3 out.dsk | --get 0 drive.dsk     a disc back to the PC

On the console `<n>` is one raw byte, not typed digits -- `LG3` from a
terminal asks for slot 51 -- which is why `dskloader.py` and the loader are
the way in from a PC.

On the CPC side the commands are `&D0, &80+sub, n`, answered as a getter, and
`&D0, &80, 0` for the job's status. `&D0`'s first byte is otherwise a ROM slot,
0-7, or since 2026-11-05 one of the LS4 extras `&40`-`&45`, so its top bit was free -- and it had to be there, because for a day they
were `&F2`/`&F3`, chosen as "absent from LambdaSpeak 3's command set". They are
not: TFM's `|GETFMODE` and `|BIGWATCH` send `&F2` and `|XBLKON` sends `&F3`,
as `docs/ls3-rom-commands.md` already said. `|GETFMODE` sends `&F2` and reads
once, so the program's next two bytes became the request -- and a speech
program's PA1-PA5 pauses are bytes 0-4: `&F2, 4, n` erased flash disc n. No
control byte is free in both command sets. `proto_test` now checks both that
`&D0, &84, 3` reaches the erase and that `|GETFMODE` followed by a pause
reaches nothing. (Before that: not `&DE`/`&DF` either, which are
`LS4_CB_FLUSH` and `LS4_CB_STOP`, missed by a grep for `case 0x..` and caught
by the compiler's "duplicate case value".)

**A disc back to the PC.** `LR<n>` sends flash disc n, or the drive's working
copy for 0, as hex lines with a byte sum at the end -- the console turns `\n`
into `\r\n`, so binary would not survive it. One line per main-loop pass, and
only when the USB transmit buffer has room for all of it, so the CPC keeps its
card and a console nobody reads cannot stall the loop. A drive download that
the CPC wrote to meanwhile says `changed`. The loader's *Flash discs* tab has
it as *save to the PC...* on each disc and a button on the drive line.

What it does, all measured on the card on 2026-11-03:

* **A save writes only the 4 KB sectors that differ.** Saving the drive into
  an empty slot took 48 data sectors and the header; `|FLASHDISC` on an
  unchanged disc took **none**. The header goes last, with the sum of the
  bytes as they now are in flash, so a save cut off half way leaves a slot
  that reads as damaged rather than wrong.
* **A swap writes the old disc back first**, like ejecting a real one. After
  a `SAVE "SWAP"` the card reported `flash disc 2, changed`, and loading disc
  1 cost four sector writes -- directory, data, header, the setting -- not 48.
  Disc 2 came back with `SWAP` on it.
* **A power cut reloads the disc the drive held.** With USB unplugged long
  enough for PSRAM to decay (`magic 354b5355`), the card booted, rejected the
  image and loaded flash disc 2 from flash; `CAT` listed `SWAP`.
* **`GO` is remembered**, on by default: the card answers the controller's
  reads from power-up.
* **A load copies 4 KB a pass** (since 2026-11-04), checking the sum as each
  piece lands. It used to copy 32 KB a pass and then sum the whole image in
  one go, while the ROM polled the card for the job's status: a pass that
  long lost a read report, a reply was left one byte short of finished, and
  the port served &EE until something replaced it -- Roland in Space then
  found no SSA-1. The bus layer now also finishes a reply the CPC has read in
  full even if a report went missing, and a mode change abandons a half-read
  one.

**The bus keeps running through a flash write.** The ROM and drum commits
disable every interrupt for each 45 ms erase and so must wait for the CPC to
look idle -- which a CPC running AMSDOS from this card never does for 45 ms.
The library masks only the interrupts that live in flash and leaves the bus
watcher, the ROM DMA counter and the latch alarm running, which is safe
because everything those reach is in SRAM (see "What was ruled out" above).
Core 1 is still parked, since DECtalk runs from flash; hence saves wait for
speech to be idle. And it masks through `nvic_hw->icer/iser` directly, because
`irq_set_enabled()` cost an evening: it clears the pending bit as it enables,
and stdio_usb's repeating timer cancels itself for good if it fires while its
worker interrupt is masked. Re-enabling in numeric order did exactly that, and
the USB console wedged after every save.

**Never erase while the CPC is running code from one of our ROMs.** Measured
on the card: 48 sector erases with the CPC at BASIC's prompt, running its own
ROM, left the screen untouched; the same 48 with the CPC waiting in an RSX
loop fetched from the card garbled the screen and froze it, twice. Each erase
draws enough current to be heard on the audio output, and the bytes the CPC
fetches from us during one cannot be trusted. So `quiet()` also requires no
ROM byte served for 20 ms and the drive motor off, or on for over ten seconds (AMSDOS turns it off from a
ticker event that far-calls into ROM 7) -- and the RSXs no longer wait for a
save: `|SAVEFLASHDISC` and `|FLASHDISC` start it and return to BASIC, where
the card does the work, and `|FLASHDISCS` shows how far it has got. A plain
`|LOADFLASHDISC` still waits, because a load writes no flash; one that must
first write the changed disc back answers 10 and returns.

Three more things the RSXs taught, each a hang or a wrong message first:

* A getter counts as "in flight" until the CPC has read all four bytes of its
  reply, and a CPC can stop short; waiting for no getter in flight waited for
  ever. The card now holds a sector back only for the 5-30 ms after a poll.
* A getter's reply advances only as the main loop drains read events, so a
  45 ms erase while the CPC reads loses events and the card can serve bytes
  twice. The ROM reads away leftovers before every request, ignores values
  that are not a status, and needs two polls to agree before it believes a
  final one.
* Nothing slow may run in a request handler. Checking a slot's sum there (190
  KB of flash) outlasted the ROM's getter timeout, which read as "this card
  has no flash discs" over a load that then went ahead. It is a job step now.

**A SAVE has to be made permanent in PSRAM too.** Before the library existed
the drive already took writes, but the boot check's sum still described the
uploaded image and PSRAM sits behind the write-back XIP cache; a reboot then
called the disc corrupt (`sum 0136ee26 vs 0137a87d`) and came up empty. Now a
write command marks the image dirty, and a quarter of a second after the
controller goes idle the sum is updated and the cache cleaned.

## The Vortex drive (2026-11-13)

The card can also be a **Vortex F1-S/D** -- the German 720K 5.25"/3.5" drive
and its own uPD765 controller -- with VDOS as the disc ROM. Vortex released
VDOS as public domain (Vortex Computersysteme GmbH, letter of 13 February
1995, on CPCWiki's VDOS page); no ROM image is kept here.

**Two places on the bus, one controller.** The Vortex controller on the
464 decodes like the DDI-1, at `&FB7E`/`&FB7F`; its 664/6128 board decodes A3
where the 464's decodes A7, which puts it at **`&FBF6`/`&FBF7`**, beside the
machine's own controller. The motor latch is `&FA7E` for both. Which VDOS
uses which, read from the ROMs (Mike's `Vortex10.zip`/`Vortex20.zip`, and
TFM's decoded 2.11 from CPCWiki):

| VDOS | for | controller | notes |
| --- | --- | --- | --- |
| 1.0, 2.0 | 464 + F1-S/D | `&FB7E` only (`LD BC,&FB7E`, four places in 2.0) | uses BASIC 1.0's variables (`&AE7B`, `&AC01`) |
| 2.0 patched | 464 beside a real DDI-1 | `&FBF6` | `tools/vdos_fbf6.py` -- four bytes |
| 2.11 | 664/6128 | per drive: `&FBF6` for a Vortex drive, `&FB7E` for an Amstrad one (`&C7C6`, the port kept at `&BE2E`) | uses BASIC 1.1's variables (`&AE5E`) -- not for a 464 |

So the card's controller has a **port pair**: `fdc_msr_port`, `&FB7E` or
`&FBF6`, in SRAM because the bus interrupt compares against it; console `VX`
moves it, the settings sector remembers it, and the 664/6128 build is on the
Vortex pair from the first instruction and never leaves it (`fdc_reads()`
still refuses anything else there). On a 664/6128 that is the point: the
machine's drive stays at `&FB7E`, the card is a second, 720K drive at
`&FBF6`, and `GO` is on in that build because nothing touches those two ports
unless a VDOS does.

**The format,** from VDOS's own parameter block (2.0 `&C133`, identical in
2.11): 80 cylinders, 2 sides, 9 sectors of 512, ids 1-9 with C = cylinder and
H = head; logical track *t* is cylinder *t*/2, head *t* mod 2; two reserved
tracks, then 4 KB blocks, DSM 176, 128 directory entries -- 704 KB for files.
`tools/mkvortex.py` writes one, blank or with files. The controller needed
nothing new for it: Batman Forever had already taken it through 80 tracks and
two sides.

**What a starved read serves had to change -- on the Vortex pair only.** A
lent responder with an empty FIFO serves the low byte of the address it
sampled. At `&FB7E` that is `&7E` -- RQM clear, CB set: every disc ROM polls
again, and the design leans on it (1,351 starved status reads in VDOS 2.0's
first session, all harmless). At `&FBF6` it is `&F6`: **RQM, DIO, EXM and CB
all set.** VDOS believed it: it abandoned the byte it was sending (the boot's
SPECIFY lost its opcode, so the controller took `E1` for a command) or read
the data port early and got `&F7`, whose bit 6 it reported as write
protection -- "Schreibschutz" -- and then crashed. So a responder lent to the
Vortex pair shifts IN to the right: the sampled address lands in the top half,
Y holds port << 16 to match, and a starved read serves `&00` and still pushes
a value above `&FF`, so the starve counters still work. The Amstrad pair keeps
`&7E` deliberately: Parados tests CB right after taking a result byte, and
`&00` would read "command over". `repoint()` in `sp0256/src/cpc_bus.c`.

**The switch: `|DDI1[,slot]` and `|VORTEX[,slot]`** (LSAI ROM; `&D0, &8C, n`,
`drive_switch()` in `firmware/flashdisc.c`). A DOS whose controller is not
where it looks crashes at its next disc access and at every boot after: the
first version moved only the port, VDOS patched to `&FBF6` was still ROM 7,
and the 464 would not start until the console's `VX` moved the drive back. So
the switch moves both: the named slot (remembered, so named once) becomes
ROM 7 -- on a 664/6128 a free number below 7 -- any other ROM 7 and the other
world's DOS go silent, the drive moves, `GO` comes on, and the ROM resets the
CPC from a stub on the stack with interrupts off, after about 1.4 s. The wait
is for the card: the slot map now reaches flash through the same gate as a
ROM image -- the CPC quiet for 250 ms -- instead of being erased on the spot
while the RSX that asked for it was still running out of the card. That also
changes `|ROMNUM` and the console's `N`: live at once, in flash a moment later.

**A remembered slot is checked, not trusted.** The same evening the slot map
was reshuffled -- Parados had gone into slot 4 over the Lisp core, and the
core was due into slot 2 over VDOS -- and a stale "slot 4 is Lisp's ROM 0"
renumbered Parados to 0 and the 464 would not boot. A plain `|DDI1`/`|VORTEX`
would have armed whatever a remembered slot held by then. So each pair's DOS
slot is kept with a sum of its 16 KB: without a matching sum a plain command
asks for the slot, and "the other world's DOS" is silenced only if its slot
still holds it. Only that one, too: a VDOS armed by hand -- setup B's -- is
not the other world's DOS as far as the card knows, and stays armed, which is
why *Back to A* switches it off first. Nor is the named slot checked for a
DOS: any ROM whose type byte is 0-2 is accepted.

**Measured on the 464, 2026-11-13** (no DDI-1; Parados in slot 4, VDOS 2.0
patched to `&FBF6` in slot 2):

* VDOS 2.0 at `&FB7E`: banner, `|DIR`, `RUN"TEST`, `SAVE"X"` on a 720K disc
  from `mkvortex.py`; 74 commands, 15,616 data reads, none starved. Read back
  with `--get 0`: VDOS's new entry and block were where the layout says,
  288 bytes changed in all.
* Patched VDOS at `&FBF6`, before the starve fix: the crash above, 170 data
  reads starved. After it: `|DIR` lists the files.
* `|DDI1,4` resets into Parados at `&FB7E`, `|VORTEX,2` back into VDOS at
  `&FBF6`; a reflash afterwards came back with the slot map, the port pair and
  the drive's disc exactly as left.
* The console's `h` (SSA-1 and DK handshakes, and the loan coming back after
  a disc access) passes with the drive on either pair.
* **Regression, back in the DDI-1 world under Parados, with the final
  firmware:** Roland in Space from flash discs 21 (DK'tronics) and 19 (SSA-1)
  speaks; a flash disc loads, CATs, takes a SAVE and goes back with
  `|FLASHDISC`; `|LSAIHELP` pages correctly. Mike, 2026-11-13: "all checks
  out".

**With the fast ROM select (2026-11-17):** the patched VDOS in a card slot
boots, `|DIR`s, `RUN`s and `SAVE`s on the 464 at `&FBF6` with `QS` on, and
FutureOS reads the same disc as its drive E ([`futureos.md`](futureos.md),
*The Vortex drive under FutureOS*). Two loan rules changed for that: `&F8FF`
now resets the controller without handing the responders back, and `&FBFE`/
`&FAEE` take them back only in a DK'tronics/SSA-1 speech mode.

**A real DDI-1 beside the card's Vortex drive, tested on 2026-11-27** on a 464
with the first rev 3 card: the DDI-1 with Parados in its ROM, the patched VDOS
2.0 in a card slot as ROM 3 (below 7, which the DDI-1's own ROM owns), the
card's drive on the Vortex pair (`VX`) with `GO` on and a Vortex disc in it, and
nothing on the card at 7. **The hardware coexists:** the two controllers sit on
different ports, nothing clashes on the bus, and VDOS read the card's disc --
136 commands, every byte served. The motor switch `&FA7E` is shared, so the
DDI-1's motor spins whenever VDOS starts the card's drive; that is harmless.

**But one DOS owns the disc at a time.** VDOS and Parados (and AMSDOS) share
the command names `|DISC`, `|DIR`, `|A` and `|B`, and each takes over the
cassette vectors that `CAT`, `LOAD` and `SAVE` go through. The 464 starts its
ROMs from 7 down, so VDOS at 3 starts last and wins: `CAT` and `|DIR` both
listed the card's disc, and `|DISC` reached VDOS's version, not Parados's.
Calling Parados's `|DISC` directly through a far call crashed the 464: a ROM's
command expects `IY` to point at its workspace, which only the firmware's own
command dispatch sets up. So the two drives are used one at a time, switched
from BASIC with the LSAI ROM's `|ROMNUM` and a reset (also tested):

    |ROMNUM,3,255    then reset: VDOS silent, the DDI-1's drive is the drive
    |ROMNUM,3,3      then reset: VDOS back, the card's Vortex drive

Do not use `|VORTEX` with a real DDI-1 fitted: it makes VDOS ROM 7, beside
the DDI-1's own ROM 7. Using both drives in one session needs a DOS that
knows both controllers, which is VDOS 2.11, and that is for the 664/6128.

**VDOS 2.11 on a 664 and a 6128 -- tested 2026-11-28** with the 664/6128
build and the first rev 3 card, at ROM 6: the card's drive under VDOS (`CAT`,
`|DIR`, `LOAD`, `SAVE` read back), and `|AMSDOS` back to the machine's own
drive (*Which setup do you have?*, C). Whether VDOS 2.11 itself drives the
machine's drive as a second drive in the same session was not tried. On a
464 a Vortex disc goes in the flash library like any other: 720K takes three
slots (flash disc 50, made with `tools/mkvortex.py`); on a 664/6128 it comes
from the PC. VDOS also assumes BASIC: under CPC Lisp as ROM 0 it overwrites
`&AC01`-`&AC06` and `&BF00` from its 50 Hz turnkey ticker, its `CAS CATALOG`
wants 4 KB where Lisp lends 2, and Roland in Space hung with VDOS 2.11
present on both the 664 and the 6128 and ran with it switched off.

## Still to do

The first two are closed and kept as the record of how; the third still
wants one capture.

* **The CPC 664 and 6128 build -- done 2026-11-06** (560e667, 8cbac39). They
  have the uPD765 built in at `&FB7E`/`&FB7F` and AMSDOS as ROM 7, and the 464
  build defaults `GO` to on when its settings sector is blank -- in one of
  those machines that would be two drivers on the data bus.
  `-DCPC_664_6128=ON` compiles the controller's read responders out (writes
  are only observed, and harmless), turns the flash disc library off, and
  never answers ROM 7: on a 6128, Parados at 7 on the card came up with the
  machine's own AMSDOS answering too, ROMDIS or not. Passed every test on a
  6128 on 2026-11-06, and on a 664, with VDOS 2.11, on 2026-11-28.
* **Parados, verified 2026-11-03** with the RQM fix: CAT, `RUN "ALFEA"` and
  SAVE all work, served from the card as ROM 7, and a flash disc save waits
  for its motor-off timer before erasing.

* **FORMAT TRACK works on the CPC** (2026-11-04): CP/M 2.2's own `FORMAT`,
  from the DDI-1 system disc under AMSDOS 0.5, formatted flash disc 6 --
  which had been a data-format disc -- as a system disc. Read back with `LR`:
  every track carries ids &41-&49, tracks 2-39 are all &E5, and tracks 0-1
  are byte for byte the system disc's, FORMAT having copied CP/M across. The
  result bytes below are still the part's specification, not a capture; CP/M
  was satisfied with them. (Until that morning it could not be reached at
  all: `param_count()` had no entry for `&0D`, so every format was answered
  Invalid Command. `sp0256/host/sector_test` formats a track on the host.)
  What follows is why it went so long untested.

  Neither disc ROM ever issues it — zero occurrences across all three traces
  — so it needs a formatter program. Driving the controller directly does not
  work for this one command: its execution phase wants the id fields at the
  speed the platter turns, and a script feeding them between frames earns
  `ST1 = 10`, Overrun, because emulated time cannot advance inside a frame
  callback. Only code running *inside* the emulation can meet that.

  Discology 6.0 was fetched for the job (its ROM is on NVG) and reaches its
  "Fast Formatter" in four keystrokes, but it reads the key matrix directly
  and resisted both natkeyboard and held ioport fields. That is a solvable
  problem and not a hard one; it was simply not worth more time than the
  command is worth.

  So the implementation follows the part's specification: parameters
  `HD/US, N, SC, GPL, D`, then four bytes a sector in the execution phase.
  **The result bytes are a reasonable guess, not an observation.** It also
  refuses to change a track's geometry — a `.dsk` holds each track at a fixed
  size, so a different sector count would mean moving every track after it;
  same geometry rewrites the ids and fills the data, anything else is
  refused rather than silently corrupting the image.

  To close it: the formatter has since run on the real card (above); what is
  still missing is a capture of a real uPD765's FORMAT result bytes to hold
  these against -- CP/M's own `FORMAT` under MAME is the obvious candidate,
  or Discology's menu once it responds there.
