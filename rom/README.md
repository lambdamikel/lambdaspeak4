# rom/

The card's own CPC expansion ROM. `rasm lsairom.asm` writes `../roms/LSAI.ROM`,
which is committed and is what `tools/romloader.py`'s `lsai` pulldown entry
uploads. [rasm](https://github.com/EdouardBERGE/rasm) is only needed to
change it.

76 RSX commands for everything this card does, and nothing it does not. The
list came out of an evening spent watching TFM's `LS3.ROM` drive this card:
most of it works, but of its 79 commands eleven sent bytes we had no case for
and four sent bytes we implemented as something else. `&E9` was `|CONFON`
there and `GETSPO` here, which put this card into text-collection mode and ate
every command after it. Since 2026-11-05 the card gives LambdaSpeak 3 those
bytes back, and this ROM reaches the card's own commands through `&D0`. See
`docs/ls3-rom-commands.md`.

**Every command, its parameters and how to call it from BASIC 1.0 are in
[`docs/rsx-commands.md`](../docs/rsx-commands.md).** This file is the why.

## What it speaks

* the five-step getter handshake with the 255 sentinel, read in Z80. BASIC
  never polls, which is what `RTC.BAS` had to do, badly, for two days
* how it finds the reply `0, value, 255, 0` depends on the status the first
  read finds. In the SP0256 modes (3F/7F/BF/FF) 0 is never a status, so it
  waits for the reply's leading 0; where 0 or 32 is a status -- DECtalk,
  Epson, LambdaDrum: 32 ready, 0 busy -- it hunts for the 255, which those
  modes never use. 32 used to go the first way, and a card that started
  talking mid-question answered BUSY, which was taken for the leading 0
* every flash disc command asks the job status first, so a card that cannot
  answer -- left in MIDI mode, say -- is reported as not answering instead of
  read as nonsense
* `&E4` once at init, so a card left in `&C7` by other software is put back
  into the five-step protocol
* never `&C7`. One read per value cannot starve, but the card fills the FIFO
  with copies and the leftovers are read by the *next* getter, so values stop
  advancing — which is how the clock came to read temperature:hours:minutes
* no getter-speed commands: `get_delay_ms` in the firmware is written and
  never read. Reads drive the sequence; there is nothing to wait for

## On BASIC 1.0

A 464 has BASIC 1.0, and it differs from 1.1 in two ways that matter here.

* **A string goes to an RSX through a variable.** `|SAY,"hello"` is 1.1 only;
  1.0 takes `a$="hello":|SAY,@a$`, and so does 1.1, so write that. The ROM
  sees the same string descriptor either way.
* **No `|` in a comment.** 1.0 tokenises `|NAME` even inside `REM` and `'`,
  and `RUN` then loses the line after it -- the line vanishes, or the program
  stops with a syntax error in a line number it does not have. `LIST` looks
  fine. `tools/mkcpcdisk.py` refuses a disc with either, or with a 1.1-only
  keyword, before it writes anything.

## Commands that write, and the ones that bite

Four need saying out loud, because three of them were found the hard way on
2026-10-28.

**`|PCMGET,page,n,addr` writes to CPC memory.** `|PCMUP` with a wrong address
only reads rubbish; this one scribbles. Without lowering HIMEM first, `&4000`
is in the middle of BASIC's variables and program and 17 KB of sample lands on
top of them — screen full of rubbish, machine gone. The ROM now works the byte
count out before telling the card anything and refuses a transfer that would
reach `&C000`, which is the screen and the firmware's workspace above it. The
bottom end is not checkable from here, so:

    MEMORY &3FFF : |PCMGET,180,34,&4000

**`|ROMUP,slot,addr` cannot write the slot it is running from.** The card
refuses that one and says so, and still consumes the 16 KB so the protocol
stays in step. It refuses only the slot that is selected when the slot byte
arrives -- the one `LSAI.ROM` itself is running from -- and every other slot
is writable. The card
serves the new image the moment the last byte lands — it writes the SRAM image
the bus reads and commits to flash afterwards — but the CPC finds a ROM's
RSXs through the list its ROM walk builds at a reset. So `|UPTEST` answers at
once only if the CPC already knew it from boot; into a slot that was silent it
is an unknown command until `|ROMNUM,slot,n` and a reset, after which the
banner shows at boot too. `ROMUP.BAS` and
`rom/testrom.asm` are the test.

**`|PCMPLAY,page,n,rate` plays what is already in the store.** It used to be
`&FE`, LambdaSpeak 3's "upload this and play it", so it wanted a RAM address
and `|PCMPLAY,180,68` answered "Bad parameter count". Nothing called PLAY should
need to be handed the data. The third parameter is the rate now, in the Hz/125
the rest of the card uses.

**`|ROMNUM,slot,number` changes the ROM map under a running CPC**, which is
documented as crashing it. 255 silences a slot; a slot with no number answers
to nothing, which is the whole of the enable logic.

## MIDI from a BASIC program

`|MIDIPIANO` plays by hand; four commands let a program play. Before them the
only way to send a note was `|MIDI` and then three `OUT &FBEE`s, which works
and reads terribly.

    |MIDI
    |MIDIPROG,1,20          Church Organ on channel 1
    |MIDINOTE,1,60,100      middle C, on
    |MIDINOTE,1,60,0        and off
    |MIDINOTE,1,64,100,25   on, half a second, off -- in one command
    |MIDICC,1,7,64          channel volume to half
    |MIDIPANIC              All Notes Off, all sixteen channels
    |MIDIOFF

**`|MIDI` first.** These write MIDI bytes and nothing else, exactly as `|HIT`
writes drum parameters and nothing else: the mode belongs to the card, not to
the command. It matters more here than for `|HIT`, because outside MIDI mode a
status byte lands in the `&8x`-`&Bx` parameter groups — `&90` sets the speech
rate — and the note and velocity behind it are spoken as allophones.

Having each command send `|MIDI`'s `&D0 &42 0` itself is the obvious idea and
does not work: inside MIDI mode `&D0` is not a control byte at all, it is
Channel Pressure on channel 1, and the byte behind it would be eaten as its
value. A mode you
are already in cannot be re-entered through a wire that passes every byte
through.

The instrument is not a parameter of `|MIDINOTE`. A Program Change is its own
message and belongs once per phrase rather than once per note — sending it with
every note reloads the patch between the notes of a chord, and plenty of
modules click or cut the release when they do.

Velocity 0 is the Note Off, which MIDI 1.0 requires every device to accept and
which `|MIDIPIANO` already sends. Channels are 1 to 16 and instruments 1 to
128, the way every chart numbers them; notes, velocities and controller values
are masked to 0..127 rather than rejected, because a value with bit 7 set would
be read as a *status* byte by whatever is listening and derail everything after
it.

### `MC WAIT FLYBACK` is not a frame

`|MIDINOTE`'s duration is in frames, and getting it right turned up a fault in
code that was already shipping. The firmware entry is six instructions: *wait
until VSYNC is 1*. Called in a loop it therefore returns instantly for as long
as the flyback lasts, and several calls collapse into one frame —
`|MIDINOTE,1,64,100,25` held its note for **thirteen** frames rather than
twenty-five. MAME is what counted them.

`waitframe` lets the flyback end first, polling PPI port B here, which costs
the width of the VSYNC pulse and no more; the remaining nineteen-odd
milliseconds still go to `MC WAIT FLYBACK`, where nothing is fetched from this
card. `waitidle` used the raw entry too and simply timed out sooner than its
comment claimed, so it uses `waitframe` now as well.

## PlayCity, and what a ROM is actually for here

`|PLAYCITY,n` `|PCINFO` `|PCCLOCK,i` `|PCREG,chip,reg,val`
`|PCNOTE,chip,ch,period,vol` `|PCOFF`

PlayCity needs almost nothing from a ROM. A tune is played by a replayer
writing the chips' ports directly, and none of these commands is in its way —
which is why they are mostly `OUT`s and not card commands. Only `|PLAYCITY`
and `|PCINFO` go through `&FBEE`, because "are you switched on, and what
clock are you at" has no port of its own to ask.

What a ROM *is* for is the three things a replayer never does:

* **Switching the emulation off.** `&F8xx` is the CPC's general expansion
  range. Put real PlayCity hardware in the chain and two cards must not both
  answer, so `|PLAYCITY,0` makes this one let go.
* **Saying what state it is in** when nothing can be heard. `|PCINFO` prints
  on/off, the clock, and whether anything has played — the last of which
  distinguishes "silent because nothing wrote to it" from "silent because it
  is off".
* **Trying a note by hand** without looking up which of `&F888` and `&F988`
  is select and which is write, or that register 7 *disables* with a one.

`|PCCLOCK` earns its place on its own. The chips power up at 2 MHz and sound
like an Atari ST; `|PCCLOCK,1` is the CPC's 1 MHz. Get it wrong and every
tune is a key out, which is the single most audible thing about PlayCity.

**`|PCNOTE`'s offsets were wrong and MAME caught it.** Every RSX parameter is
*two* bytes, so four of them run from `(ix+6)` down to `(ix+0)`. Written as
though there were five, it put the period's low byte in the high register and
played the left chip's note on the right one — and the command still returned
`Ready`, because nothing about it was a syntax error. A port trace in MAME
showed the wrong register numbers immediately. `PLAYCITY.BAS` on the demo
disc is the same test by ear.

## `|PIANO` and `|MIDIPIANO`

The same 38 keys, the same notes, two different instruments behind them —
`|PIANO,sample` plays the card's own PCM store, `|MIDIPIANO,instrument,channel`
plays whatever is on the MIDI port.

They read the keyboard in different ways, and that is the whole of the
difference. `|PIANO` takes characters from the firmware's buffer, which reports
presses and never releases; a sample has its own decay, so that is enough.
MIDI has no decay — a note sounds from Note On until Note Off — so
`|MIDIPIANO` reads the key matrix with `KM TEST KEY` instead and keeps 38 bits
of what is sounding, which is what lets a note last exactly as long as you hold
it and a chord release one finger at a time.

It costs 52 `KM TEST KEY` calls a pass and about 1.4 frames to make them, so
the matrix is read some 35 times a second. The pass waits for frame flyback,
which is both where the firmware's own scanner updates that matrix and twenty
milliseconds spent in the CPC's lower ROM rather than fetching from the card.

The CPC's matrix has no diodes: three keys sharing rows and columns conjure a
fourth, so a dense chord can sound a note nobody played. `f0` is All Notes Off
for when that leaves something hanging, and leaving the command sends it on all
sixteen channels anyway.

The numeric keypad picks the instrument — `f4`/`f6` by one, `f2`/`f8` by eight,
and the General MIDI name is on screen as you go. It has to come off the matrix
too: `KM READ CHAR` hands back BASIC's keypad expansions, so `f5` arrives as
`5`, indistinguishable from the `5` that is F sharp. `f7`/`f9` change MIDI
channel, which is worth having because channel 10 is the General MIDI drum kit
— the same two rows, one percussion instrument per key.

`emu/midipiano.lua` is the test: it taps `&FBEE` in MAME, decodes the stream as
MIDI and presses and *releases* matrix keys on a schedule, because nothing that
types can test a key being held.

## Getters print when asked for nothing

`|VERSION`, `|MODE`, `|TEMP`, `|TIME` and `|DATE` take an `@var%` and will also
just print, because `@var%` needs the variable to exist already and asking the
clock the time from the keyboard was otherwise three statements.

`|MODE` prints the mode's name and the five LED bar bits with it. In a mode
that eats every byte — MIDI, serial, echo — no getter can run at all, and it
says so rather than answer: it used to mask the reading and clamp
anything out of range to 12, which is Epson, so a card in MIDI mode reported
"mode 12: Epson" with complete confidence.

LambdaDrum is not one of them. A parameter there always has its 0 in front
of it, so a control byte arriving without one is let through to the command
dispatch, and `|MODE` and the other getters answer as usual.

The DK'tronics modes, `&E1` and `&EC`, are the other case where nothing
comes back, for a different reason: the card is silent at `&FBEE` there, as
a DK'tronics synthesiser is, and every getter reads `&FBEE`. So `|MODE`, the
clock readers and the flash disc commands want `|SSA1` first, and the flash
disc commands' "card is not answering" says so: `In DK mode? |SSA1 first.` See
`docs/rsx-commands.md`, *Modes*.

## MODE 2, or fit in 40?

Both, depending on whether the command owns the screen.

**`|LSAIHELP`, `|LSINFO`, `|BIGCLOCK`, `|PIANO` and `|MIDIPIANO` set MODE 2
and clear it.**
They have the screen for as long as they run, and their text is 54 to 61
columns wide, so there is nothing to lose and a lot to gain.

**Everything that prints a note in passing fits 40 instead**, which is MODE 1
and the CPC's default. Changing the mode to deliver two lines of explanation
would wipe whatever the user was looking at *in order to explain something* --
`|PCMGET`'s refusal and `|MODE`'s "cannot be read in this mode" are exactly
the moments when the screen behind the message is the context for it. Wrapping
mid-word is survivable; clearing is not.

`tools/romtext.py` checks the second half of that and exits non-zero if an
incidental message has grown past 40 columns, because it is the kind of thing
that creeps back one helpful clarification at a time.

## Flash discs

    |LOADFLASHDISC,n    flash disc n into the drive (1-54)
    |SAVEFLASHDISC,n    the drive's disc into slot n
    |FLASHDISC          the drive's disc back into the slot it came from
    |FLASHDISCS         what the slots hold, which one is in the drive, and
                        how far a save has got -- a page at a time
    |ERASEFLASHDISC,n   delete flash disc n, and free every slot it used
    |DDI1[,slot]        the drive at &FB7E, that slot's DOS as ROM 7, reset
    |VORTEX[,slot]      the drive at &FBF6 (a Vortex F1-S/D), likewise
    |DSKCOPY            the card's drive onto a real disc in drive A

The card keeps up to 54 disc images in flash, and the drive is a working copy
of one of them in PSRAM; `firmware/flashdisc.c` has the design. The commands
are `&D0, &80+sub, n`, answered as a getter, and `&D0, &80, 0` for the job's
status -- in the top bit of `&D0`'s slot byte, because no control byte is free
in both this card's and LambdaSpeak 3's sets. They were `&F2`/`&F3` for a day,
and TFM's `|GETFMODE` sends `&F2`: the bytes after it could erase a disc.
`docs/disc-emulation.md` has the story.

**A save is started, not waited for.** The card must not erase flash while the
CPC is running code out of one of its ROMs: 48 erases with this ROM's own wait
loop running garbled the screen and froze the machine, where the same 48 with
the CPC at BASIC's prompt did nothing. So `|SAVEFLASHDISC`, `|FLASHDISC` and
`|ERASEFLASHDISC` hand over and return to BASIC, the card does the work there, and
`|FLASHDISCS` says how far it has got -- running it pauses the save, harmlessly.
A plain `|LOADFLASHDISC` does wait, because a load writes no flash; one that
must first write a changed disc back says so and returns.

`|DDI1` and `|VORTEX` (`&D0, &8C, n`) switch the drive between the DDI-1's
`&FB7E` and the Vortex F1-S/D's `&FBF6` **together with the DOS ROM**, then
reset the CPC: a DOS whose controller is not where it looks crashes at every
boot, which the first version -- port only -- proved. The reset runs from a
stub copied onto the stack, interrupts off, after about 1.4 s, so the CPC is
fetching nothing from the card while the new slot map reaches flash.

**`|DSKCOPY` is `DSKCOPY.BAS` without the disc.** Its engine is
`disk/asm/dskcopy_core.inc`, included here with `org #4000,$` -- assembled for
`&4000`, stored in this ROM -- and copied to `&4000` before it runs, because it
keeps its variables beside its code. The RSX asks, then calls it once a track
and prints what it says; `DSKCOPY.BAS` does the same from BASIC, with the same
bytes. The engine copied Roland in Space onto a 3" disc on a 664 through
`DSKCOPY.BAS`, before it gained its two checks for a controller that is not
there; with them, `|DSKCOPY` copied the whole demo disc onto itself in MAME
through the DDI-1's controller -- a test build reading drive A as the "card" --
and reported the missing card drive cleanly in MAME's plain 464. On a real
464 with a DDI-1, `|DSKCOPY` then copied the demo disc from the card's drive
onto a 3" disc, and the copy ran (2026-11-28).

**`|FLASHDISCS` pages.** Thirty discs are more than a screen, so a full
window stops at `SPACE=more ESC=stop`; holding SPACE holds the list anywhere,
and ESC stops it. The keys are read with KM TEST KEY, from the key map the
firmware's scan keeps, and ESC is looked at after every character of a label
and remembered -- a line takes a quarter of a second, and a tap fitted between
two looks. ESC also kicks BASIC's break event: at the Ready prompt BASIC drops
it, in a program it pauses as for any ESC (ESC again is Break). Checked in
MAME on a 464 and a 6128, with a 40 ms tap.

**`|ERASEFLASHDISC` asks first**: `Erase flash disc 3: my games? (Y/N)`, and
only Y erases. It waits in KM WAIT CHAR, in the CPC's own ROM, so nothing is
fetched from the card while it waits. An empty slot, or one inside a bigger
disc, is refused before the question. It erases the slot's header, which frees a disc that
spans several slots all at once. If that disc is in the drive it stays
there, with no slot any more: `|SAVEFLASHDISC,n` gives it a new one.

**Getters near flash writes need care, and these take it.** Each request first
reads away anything an earlier, abandoned reply left queued; a value that is
not a status is ignored; and a final answer counts only when two polls agree.
Each of those was a wrong message or a hang first -- docs/disc-emulation.md
has them.

**A card that is not answering is said so.** Every flash disc command first
asks the job status, which is answered 0 to 10 and never 255 -- 255 is what a
getter returns when the card never replied. A card in MIDI mode sends every
byte out of its MIDI port, and `|ERASEFLASHDISC` used to read the 255s as a
slot and a 255-character label: a screenful of arrows, slowly. Now each
command stops at `The card is not answering.`, with the two ways out: `In
MIDI mode? |MIDIOFF first.` and `In DK mode? |SSA1 first.`

**A CPC reset clears what a program left half-done** -- `&F0` or `&C0`/`&C1`
waiting for their byte, a half-sent command, an interrupted upload,
`|SPO`/`|PHON` waiting for a carriage return -- on the `&F8FF` the firmware
writes. **Not the modes**: MIDI, serial and echo mode stay, because the
firmware also writes `&F8FF` when `RUN"` starts a machine-code program, and
leaving MIDI mode there broke TRACKER and Tab Composer (2026-11-05). After a
reset in MIDI or serial mode, `|MIDIOFF`; the flash disc commands say so.

## Deliberately absent

`|EPSON`: `&EF` is reachable from LambdaSpeak 3 software, and the card's Epson
parser handles only `:-)n` (it strips the icons), so an RSX would promise more
than it does. Nor LS3's `|CONFON`, `|CONFOFF`, `|BLOCKON`, `|BLOCKOFF` and
`|SPEAKMODE`: LS3.ROM covers them, and since 2026-11-05 their bytes mean on
this card what they meant there.

## |BIGCLOCK

The time in big digits, with the date and temperature under it. SPACE speaks
all three, Q quits.

The font is Michael's own, from `ZAHLEN.BAS` on `mwsoft1.dsk`:

    Zahlen fuer die Interrupt-Uhr
    (C) 1987 by Michael Wessel. MW-Soft 20.10.1987

That program POKEd 770 bytes to `&9CF0` and saved them as `zahlen.bin` for its
`DIGI-UHR.BAS` to load. 11 glyphs of 10 rows of 7 is exactly 770, so the file
was the table now in `bigfont.inc`, generated from its `DATA` statements rather
than retyped. `*` is the solid block `CHR$(143)` and `1 2 3 4` are the rounded
corners `CHR$(214) CHR$(215) CHR$(213) CHR$(212)` — all ordinary characters in
the CPC's own set, so nothing needs defining and the digits draw with TXT
OUTPUT alone. MODE 2, because eight glyphs seven wide want 80 columns.

Not TFM's `|BIGWATCH`: lifting that would be the same licence problem this
project already refuses for Amstrad's 1985 driver. This is Michael's own code,
thirty-nine years on, reading a clock it never had.

## Notes for changing it

A ROM has no writable storage of its own, so nothing here reserves any RAM:
what state there is lives in registers or on the stack. `|BIGCLOCK`'s only
state is the previous seconds, carried in `B` and saved around every firmware
call; `|SPSCREEN`, `|MIDIPIANO` and `|FLASHDISCS` carve 8, 12 and 4 bytes off
the stack for the length of the call.

The jump block and the name table are **parallel lists**, and entry 0 is not a
command: it is the initialisation the ROM walk calls once per reset, and name 0
is the ROM's own name. Getting that wrong is what made the vector head ROM
start itself at every boot. The name has a space in it so it cannot be typed.

`jr` to the helpers does not reach — the ROM is larger than ±127 bytes — so
they are called with `jp`. Adding code in the middle of a routine can push an
existing `jr` out of range, which is a build error and not a silent one; three
of them turned into `jp` when `|PIANO` grew its transpose block.

**`OUT (C),A` uses all sixteen bits of BC**, so a byte counter cannot live
there; the block transfers count in DE. `|ROMUP` got this exactly wrong and had
`ld de,SSA1` with the count in BC, so it wrote 16 KB to ports `&4000` down to
`&0001` — the gate array, the CRTC, the PPI. It could never have done anything
but destroy the machine, and it survived that long because nobody had run it.
The lesson is narrow: a transfer loop here has one correct register assignment
and it is worth reading twice.

`|PIANO` keeps the sample in `D`, the transpose in `E`, and the note and voice
in `H` and `L`, which works because `send` touches only `AF` and `BC`. That is
what lets a keyboard with mutable state live in a ROM that has none.

## Reset the CPC after every upload

An upload is served at once: `ld_rom_write()` in `firmware/rom_hw.c` writes
the SRAM image the bus reads and commits it to flash afterwards. What a
running CPC does not pick up is its ROM walk — it learned the RSX names, and
ran each ROM's init, at its last reset — so the upload is not fully in effect
until the CPC is reset, as `|ROMUP` above says.

That cost a round of debugging on 2026-10-28: a getter fix was uploaded, tested
without a reset, reported as still broken, and chased as a second bug in the
store path. It was the same bug, in the image still running. The fix had worked.
(At the time, re-uploading `LSAI.ROM` and typing the RSX again ran the OLD
code, silently. Uploads have since gone straight into the image the bus
serves.)

So: upload, reset, test. The card's `n` report checksums the image the bus is
serving, which is what the CPC fetches -- but not whether the CPC has re-read
the names since.
