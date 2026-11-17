# FutureOS beside a LambdaSpeak 4

[FutureOS](https://futureos.de) is TFM's operating system for the CPC, and
it knows a LambdaSpeak III. Next to this card it runs, but only with its ROMs
on a real ROM board and three small patches. These are the gotchas, found on
Mike's 464 on 2026-11-16 and 17, first by the cpc-lisp session in MAME and on
the card, then measured from the card's console. **`tools/fosroms.py ...
--card` makes all three patches**; the rest is setup.

FutureOS is free for non-commercial use. No FutureOS image is kept here, and
the tool carries only the few bytes it checks before it patches.

## Setup that worked

* **A 464**, the card with `GO` on, its drive at `&FB7E`/`&FB7F`, Parados in
  a card slot as ROM 7.
* **FutureOS's ROMs on a FlashGordon** (PulkoMandy's ROM board), not in the
  card's slots -- see gotcha 1.
* **A RAM expansion that does `&C3` like a 6128.** The X-MEM has the C3 bug
  and fails; Revaldinho's RAM card in configuration 8 works.
* **The ROMs patched with `--card`**, put on the installer disc in place of
  its own: `tools/fosroms.py SRCDIR OUTDIR 1 2 3 4 --card`, where SRCDIR
  holds the `FOSC-A.ROM` ... `FOSC-D.ROM` from the installer disc (built for
  ROMs 10-13; with or without their AMSDOS header). The installer's own
  renumbering to 1-4 is byte-equal to this tool's.

Mike's verdict with all of that: it works.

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
