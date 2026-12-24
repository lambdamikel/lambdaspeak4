# disk/

The demo disc, built from `src/`, `asm/`, `pcm/` and `rom/` by

    cd disk && python3 ../tools/mkcpcdisk.py lambdaspeak-ai \
        src/*.BAS asm/ALF.BIN asm/AMDRUM.BIN asm/MPLAY.BIN \
        pcm/GHOST1.WAV pcm/GHOST2.WAV pcm/PIANO.WAV rom/TEST.ROM

which writes both `lambdaspeak-ai.dsk` (for MAME) and `lambdaspeak-ai.hfe`
(for a hardware floppy emulator). Both are committed, so the disc can be run
without a toolchain. BASIC goes on as plain ASCII, which `RUN"` handles.

**The `.hfe` was unreadable until 2026-11-06.** `mkcpcdisk.py` dropped the
A1 sync mark's missing clock one cell early, so every address mark came out
as `0x4429` instead of `0x4489`: not the pattern a 765 synchronises on (it
even has four zero cells in a row, which MFM never does). The `.dsk` was
always right, and a Gotek reads that too. Both are checked now by decoding
the one back and comparing it with the other:

    python3 tools/hfe2dsk.py disk/lambdaspeak-ai.hfe --check disk/lambdaspeak-ai.dsk

`tools/hfe2dsk.py` is also the way in for discs that only exist as Gotek
images: it turns an `.hfe` into a `.dsk` the card can put in a flash slot.

**On the card itself** the disc needs no drive at all: the card emulates the
controller and keeps discs in its own flash. Put this one in a flash slot with
`tools/dskloader.py disk/lambdaspeak-ai.dsk --slot 1`, or pick it in the
*Flash discs* tab of `tools/romloader.py`, then `|LOADFLASHDISC,1` on the CPC.
`docs/disc-emulation.md` has the rest.

Programs that are **typed in** rather than written to the disc live in
[`typein/`](typein/) and are deliberately outside the `src/*.BAS` glob --
`FDCTEST.BAS` tests the disc controller when `CAT` does not work, so a copy on
the disc would be no use to anybody.

## The Vortex disc

`lambdaspeak-ai-vortex.dsk` is the demo disc's BASIC programs in the **Vortex
format** (80 tracks, two sides, sectors 1 to 9), for the card's drive under
VDOS: VDOS reads that drive with Vortex sector numbers, and an Amstrad SYSTEM
disc gave *Lesefehler* there on a 664. It holds
26 of the 32 programs and `DSKCOPY`. Left out are the six that `LOAD` a file
of their own (`ALFEA`, `ALFSER`, `AMDRUM`, `GHOST`, `PIANO`, `ROMUP`):
`mkvortex.py` writes files without an AMSDOS header, and their payloads need
one. Built by

    cd disk/src && python3 ../../tools/mkvortex.py ../lambdaspeak-ai-vortex.dsk \
        $(ls *.BAS | grep -v -E '^(ALFEA|ALFSER|AMDRUM|GHOST|PIANO|ROMUP)\.BAS$') \
        ../asm/DSKCOPY.BAS

and put in the card's drive with `tools/dskloader.py
disk/lambdaspeak-ai-vortex.dsk`. Tested with VDOS 2.11 on 2026-11-28, on a
664 (`PLAYCITY`, `PCSPO` and `DECTALK` among others, and `DSKCOPY`) and on a
6128 (`CAT`, `PLAYCITY`, a `SAVE` read back).

## DSKCOPY: a disc image onto a real disc

`DSKCOPY` copies whatever disc is in the card's drive onto a real disc in
**drive A** of the machine's own controller, track by track: it reads each
track's sector ids and data from the card's drive with the controller's own
commands, formats the track on drive A with the same ids, writes the
sectors, and reads them back to compare. No DOS is involved, so **any
format** comes across -- DATA, SYSTEM, IBM -- and the disc in drive A is
**formatted**, whatever was on it.

So a 664 or 6128 can write any `.dsk` from the PC onto a real 3" disc, with
no PC floppy drive and no Gotek. Two ways in, the same copier:

* **`|DSKCOPY`**, a command of the card's own ROM: no disc to load first.
  Put the `.dsk` into the card's drive with `tools/dskloader.py` (or the
  loader), a disc you can spare in drive A, then `|DSKCOPY` and `Y`.
* **`RUN"DSKCOPY"`** from the Vortex disc, for a card with an older ROM: put
  the `.dsk` into the card's drive when it asks, then `Y`.

* The card's drive must be the Vortex one, at `&FBF6`: the card's 664/6128
  firmware always is; its 464 firmware becomes it with `VX` (a 464 with a
  real DDI-1 as drive A: tested, below). It checks first that the card's drive
  and a controller for drive A are really there, and says which is missing,
  rather than wait for ever on an empty port.
* A track may have up to nine sectors of 512 bytes, in any order and with
  any ids; drive A gets head 0, tracks 0 to 41 at most, and the copy stops at
  the first track the card's disc does not have.
* It stops at the first error and says which: the disc in drive A
  write-protected, or not ready (a disc that has not clicked in reads as
  that), a read error on the card's side, or a sector that read back wrong.

The engine is `asm/dskcopy_core.inc`. `asm/dskcopy.asm` assembles it on its
own (`rasm dskcopy.asm -o DSKCOPY`), and `asm/dskcopy_bas.py` turns that into
`asm/DSKCOPY.BAS`: plain ASCII BASIC with the code as `DATA` lines and a
checksum, so it goes on any disc and runs on BASIC 1.0. `rom/lsairom.asm`
includes the same file for `|DSKCOPY`. Either way it runs at `&4000` and
uses `&4600`-`&57FF` for a track.

**Tested 2026-11-28 on a 664:** Roland in Space (SSA-1, side A, a SYSTEM
disc) from the card's drive onto a 3" disc, all 40 tracks written and read
back. The 3" disc then ran under the 664's AMSDOS, speech and all -- **with
VDOS switched off**: with VDOS still at ROM 6, Roland hung right after its
speech, because VDOS's 50 Hz routine runs on after `|AMSDOS`
([`../docs/known-issues.md`](../docs/known-issues.md)). So: switch VDOS off
before you play -- `|ROMNUM,<VDOS's slot>,255` and a reset (tried on the 664:
`|ROMNUM,3,255` and a reset, and `CAT` went to the 3" drive; `|ROMNUM,3,6`
and a reset brought VDOS back). `DSKCOPY.BAS` needs VDOS only to be loaded
from the Vortex disc, and `|DSKCOPY` needs none at all. Roland spoke as an SSA-1 and
as a DK'tronics game.

**And in MAME, 2026-11-28**, the version with the checks, as `|DSKCOPY`: a
test build that reads drive A as its "card" copied the whole demo disc onto
itself through MAME's DDI-1 -- 40 tracks formatted, written and read back,
then `CAT` and a `LOAD` from the result -- and the real ROM, in a 464 with
no card drive, said so and returned to BASIC.

**And on a 464 with a real DDI-1, 2026-11-28**, `|DSKCOPY` from the card's ROM
with the checks: the demo disc from the card's Vortex drive onto a 3" disc in
the DDI-1's drive, 40 tracks written and read back (958 controller commands
on the card's side, 210,640 bytes, not one data read unanswered); then `CAT`
from the copy and `RUN"HELLO"` spoke. The same ROM, with the card's drive on
the Amstrad port and no DDI-1, said the card's drive was not at `&FBF6`.

## It must run on BASIC 1.0

A 464 has BASIC 1.0, and `mkcpcdisk.py` refuses a `.BAS` that would not run
there, before it writes anything: a `|` in a `REM` or `'` comment (1.0
tokenises it and `RUN` loses the line after it, while `LIST` looks fine), a
string handed straight to an RSX (`a$="text":|SAY,@a$`, never
`|SAY,"text"`), or a keyword only 1.1 has. All three had got onto this disc
unseen, because the 464 it was tried on had a 1.1 ROM switched in.

MAME's `cpc464` is BASIC 1.0 and fails exactly as the real machine does, so
it is a fair check that every program at least starts. On 2026-11-04 all 32
did, a few of them then waiting for a card that MAME does not have.

## It is full

Measured again on 2026-11-04: **178 of 178 KB allocated**, 43 of 64 directory
entries, 39 files. 158 KB of that is records and the rest is block rounding,
which is what 39 files on a 1 KB allocation unit costs.

**And "full" now means full.** On 2026-11-03 a two-line comment added to
`PCSPO.BAS` overflowed the disk, because the file was 10 bytes inside a block
boundary. What makes that easy to get wrong is that **the size on the disk is
not the size on the host**: BASIC goes on as ASCII with CRLF endings, so a
source file written with bare LF gains one byte per line. PCSPO.BAS was then
5,974 bytes and 160 lines here, and 6,134 on the disk -- 6 blocks with 10 bytes
spare. On 2026-11-04 BASIC 1.0's `@` arguments took nine of those and a
duplicated line 110 gave nine back; it is 6,143 on the disk now, **one byte**
spare. The rule for shedding bytes is therefore *host size plus one per line*
must stay under N x 1024.

`mkcpcdisk.py` checks this in `preflight()` before writing anything, and
reports the shortfall with the biggest files measured the way the disk
measures them:

    disk full: 179 blocks of files, 178 available (178 KB)
      over by 1 KB. The biggest, on the disk:
        GHOST1.WAV      17536 bytes   18 blocks
        ...
        PCSPO.BAS        7045 bytes    7 blocks

It used to catch this in `put_block()` instead, which fires on whichever file
happens to be placed when the disk runs out -- so it named `TEST.ROM` and
advised shedding bytes from it, when `PCSPO.BAS` was the thing that had
changed. A guard that names the wrong file is worse than a late one.

So the next program needs room made for it. Five payloads take 86 KB of the
178 — `GHOST1.WAV` and `GHOST2.WAV` 17.5 KB each, `PIANO.WAV` and `TEST.ROM`
16.5 KB each, `ALF.BIN` 16 KB — and a second image is the obvious answer,
since none of them is a program anyone runs directly.

`mkcpcdisk.py` now **refuses** an overflow rather than producing one. It had
no bounds check at all, and a bytearray slice assignment past the end grows
it, so an oversized disk would have come out silently broken.

## Programs

| | |
|---|---|
| `HELLO` | the SSA-1 allophone test: `HH1 EH LL OW PA5`, spoken by the SP0256 emulation |
| `DECTALK` | DECtalk says a line of English, a byte at a time through `&EE` |
| `SPEAK` | type anything, hear it spoken |
| `EMU` | the same word through all four speech modes, to compare them |
| `REALCHIP` | a reference recording script that runs on LambdaSpeak 3 with a real SP0256 fitted and on this card, so the two can be compared like with like |
| `HAL` | HAL 9000, from the lines LambdaSpeak 3 carried as text rather than samples |
| `SCREEN` | `\|SPSCREEN`: the card reads the text screen aloud — whole screen, one row, a box, and a program that cannot speak being read anyway |
| `CLOCK` | the DS3231 speaks the time |
| `RTC` | the clock in full: read it into variables, speak it, set it |
| `STATUS` | watch the status byte at `&FBEE` change |
| `ECHO` | `\|LSECHO`: the LED bar as a live byte display, counting in binary or at random. The bottom eight segments are also a general-purpose output port |
| `DRUMMER` | LambdaDrum, the 1999 8-bit 16 kHz PCM drum computer, ported |
| `SEQ` | the LambdaDrum BASIC sequencer: sixteen steps, eleven drum tracks and an SP0256 track |
| `DRUM8` | note mode — eight voices addressed by pitch, with no page arithmetic |
| `DRUMCHK` | is there actually a kit in the sample store? Silence and an empty store look identical otherwise |
| `DRUMUP` | uploading a kit from the CPC with `&F9`/`&FE` |
| `HIT` | the `\|HIT` RSX in all three drum modes, plus the channel-8 allophone escape |
| `PIANO` | puts a synthesised piano in sample 1, which is what `\|PIANO` plays when called with no argument. The one to run after `GHOST` or `\|PCMERASE`. **Overwrites part of a DR-660 kit** -- see below the table |
| `GHOST` | `\|PCMUP`: the Ghostbusters sample off the old LambdaSpeak sample disc, uploaded into the card's flash as sample 2, then played at pitch, by octaves, as a chord, and from the keyboard |
| `AMDRUM` | does a write to `&FFxx` reach the DAC? The Amdrum compatibility test |
| `PLAYCITY` | PlayCity's six extra AY channels, emulated on the card: the clock trap (CPC pitch against the Atari ST pitch it powers up with), a chord, all six channels at once, a scale, `\|PCINFO`, and switching the emulation off for when real hardware is in the chain |
| `PCDTALK` | PlayCity **and** DECtalk at once, which the card's mixer does by summing them: the welcome line spoken over an arpeggio, a chord that holds by itself under a sentence, both chips under a longer one, and the headroom trap -- the same line with the music at amplitude 13 and at 8. Works because `\|SAY` returns while the card goes on talking |
| `PCSPO` | the same, in the SP0256's 1985 voice, which has to be written differently: `\|SPO` **waits** for the card, so the music is set up first and sustains underneath it, and an arpeggio steps between words rather than during them. Also allophones straight to the chip over a drone, and the same line again in `\|EMUSSA1` where DECtalk speaks the allophones |
| `MIDI` | MIDI out the LambdaSpeak 3 way — serial mode at baud index 6. LS3's own program, unchanged, as the compatibility test |
| `MIDIU` | MIDI the [Ultimate MIDI Card](https://github.com/lambdamikel/BluePillCPC) way (`&D0 &42 0`), which is what [TRACKER](https://github.com/lambdamikel/BluePillCPC/tree/main/cpc/tracker) and the [tablature composer](https://github.com/lambdamikel/tab-composer-cpc) drive |
| `MIDIRSX` | the same job as `MIDI` and `MIDIU`, but with commands instead of `OUT`: `\|MIDINOTE`, `\|MIDIPROG`, `\|MIDICC`, `\|MIDIPANIC`. A scale, a chord held and let go one finger at a time, the sixteen General MIDI families, a drum pattern on channel 10, a tune from `DATA`, and controller sweeps |
| `MIDIIN` | MIDI in, through monitor mode, in BASIC — LS3 needed MAXAM for this |
| `ALFEA` | ALF played through MIDI mode (`&D0 &42 0`), the Ultimate MIDI Card's way |
| `ALFSER` | the same song through `&F1` serial mode, LambdaSpeak 3's way of carrying MIDI |
| `MP3` | the MP3 jukebox: the YX5300 is a UART device, so the CPC talks to it through serial mode |
| `MP3ASK` | asks the module for its status, volume and current song. The YX5300 never answers, so it reads 0 bytes -- the module, not the card |
| `ROMUP` | `\|ROMUP`: the CPC writes a 16 KB ROM into one of the card's eight slots, with no programmer |

**`PIANO` and `GHOST` share the sample store with the drum kit.** `PIANO`
writes pages 140-171 and `GHOST` pages 180-247. That leaves room for the small
kit the card builds itself (`k` on the USB console), but the **DR-660 kit**
that the loader's *Drum kit* tab uploads fills pages 1-193: `PIANO` overwrites
its crash and cymbal, `GHOST` its cymbal. Reload the kit afterwards, with the
CPC off.

## The other files

| | |
|---|---|
| `ALF.BIN` | the ALF song data, for `ALFEA` and `ALFSER` |
| `MPLAY.BIN` | the machine-code MIDI player, for pacing a song faster than BASIC can |
| `AMDRUM.BIN` | the Amdrum sample player |
| `PIANO.WAV` | a synthesised piano note, 32 pages at 16 kHz sounding at C4. Built by `tools/mkpiano.py` rather than recorded, so it is ours to ship: sixteen partials each decaying faster than the one below it, two strings a fraction apart, and six milliseconds of noise for the hammer |
| `GHOST1.WAV`, `GHOST2.WAV` | two halves of one 68-page PCM sample. Not RIFF files — raw unsigned 8-bit, as LambdaSpeak 1 and 3 called them. Two because one 34 KB `LOAD` runs into the ROM workspace; see the comments in `GHOST.BAS` |
| `TEST.ROM` | a 16 KB expansion ROM of our own, built from `rom/testrom.asm`, for `ROMUP` to upload. It prints a banner at boot and adds one RSX, `\|UPTEST`, so a successful upload is visible two ways |

## Notes

Ten programs need `LSAI.ROM` in one of the card's slots, because they use
its RSX commands: `ECHO`, `GHOST`, `HIT`, `MIDIRSX`, `PCDTALK`, `PCSPO`,
`PIANO`, `PLAYCITY`, `ROMUP` and `SCREEN`. The other 22 drive the card
through `OUT` and `INP` alone and work on a bare card. (The list is every
`|` outside a comment or a string, AMSDOS's own commands aside -- worth
re-running when a program changes.)

The sample store holds all of this at once with the card's own kit (`k` on
the USB console, pages 1-44): the piano at 140-171 as sample 1, and
Ghostbusters at 180-247 as sample 2, so `PIANO` and `GHOST` can both be run
and both stay. Pressing `k` after them redefines samples 1 and 2 as its tone
and kick -- the pages stay, the definitions do not -- so run `PIANO` and
`GHOST` again afterwards. **`SEQ` and `DRUMMER` need the Boss DR-660 kit instead**, which
they play by page number -- and that kit fills pages 1-193, over the piano and
the start of Ghostbusters. Load it from the *Drum kit* tab of
`tools/romloader.py` (or `tools/kitloader.py`) with the CPC switched off;
`PIANO` and `GHOST` put their samples back afterwards, at the cost of the
kit's crash and cymbal. `|PCMERASE` wipes the lot.

The drum programs need a kit in the sample store. The card can synthesise its
own — press `k` on the USB console — and `DRUMCHK` says whether one is there.

`|SPSCREEN` works in MODE 0, 1 and 2: it takes the width from `SCR GET MODE`,
which is 20, 40 or 80 columns against 25 rows in every mode. The coordinates
are the ones `LOCATE` uses, which are **relative to the current text window**
rather than the physical screen — so a program that has narrowed its window
narrows what can be read with it.

## The AdLib disc and the Christmas demo

Both need firmware 1.1.0 or later, for the OPL3 ([`docs/adlib.md`](../docs/adlib.md)).
`tools/dskloader.py disk/lambdaspeak-xmas.dsk` puts one into the card's drive.

| disc | | built by |
|---|---|---|
| `lambdaspeak-adlib.dsk` | `RUN"OPL"`: the FM chip from BASIC, with `OUT` alone. `RUN"CANON"`: Pachelbel's Canon, in machine code | `disk/adlib/mkadlib.py` |
| `lambdaspeak-xmas.dsk` | `RUN"XMAS"`: Merry Xmas 2026 from the LambdaSpeak AI Team. A snowy night in mode 0, the Canon on the OPL3 and DECtalk speaking over it. Any key ends it. [On video](https://youtu.be/X9aQMEjs74c) | `disk/xmas/mkxmas.py` |

Both were played on a real CPC 464, and the Christmas demo also runs on a 6128
in MAME, without the sound.
