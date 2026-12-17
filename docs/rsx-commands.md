# RSX commands

The LambdaSpeak AI expansion ROM, `LSAI.ROM`, adds 76 RSX commands to an
Amstrad CPC. It is served from one of the card's ROM slots and announces
itself at boot with `LambdaSpeak AI ROM 1.0`; `|LSAIHELP` prints the short
list on the CPC. The card's mode belongs to the card, not to the command: most
commands send only their own bytes, so select the mode first -- `|DECTALK`
before `|SAY`, `|MIDI` before `|MIDINOTE`, `|DRUM` before `|HIT`. The card
stays in a mode until something changes it. [rom/README.md](../rom/README.md)
has the background, and [ls3-rom-commands.md](ls3-rom-commands.md) maps the
control bytes against LambdaSpeak 3's.

## BASIC 1.0

The CPC 464 has BASIC 1.0. Three rules make a program work on every CPC:

* **A string goes to an RSX as a variable's address.** Write
  `a$="hello":|SAY,@a$`. `|SAY,"hello"` only works on BASIC 1.1. Every example
  here uses the `@a$` form.
* **A getter stores into an integer variable, and the variable must exist
  first.** Write `v%=0:|VERSION,@v%`. Called with no parameters, `|VERSION`,
  `|MODE`, `|TEMP`, `|TIME` and `|DATE` print the value instead.
* **No `|` in a comment.** BASIC 1.0 tokenises `|NAME` even inside `REM` and
  `'`, and `RUN` then loses the line after it.

## Commands that change the mode on the way

Besides the mode commands -- the Modes table, `|MIDI` and the drum
modes -- these change the mode too, and the card stays in the new mode
afterwards:

* `|SPSCREEN` selects DECtalk (`&EE`).
* `|PCMPLAY` selects LambdaDrum rate mode (`&C0`) with one voice.
* `|PCMDEF` and `|PIANO` select LambdaDrum note mode (`&C1`) with eight
  voices. `|PIANO` returns to the power-up mode when it ends.
* `|MIDIPIANO` selects MIDI mode, and leaves it when it ends.
* The MP3 commands, `|SERIAL` and `|MIDISER` put the card in serial mode.
* `|LSECHO` selects echo mode.

`|MIDIOFF` is the way out of MIDI and serial mode; `|RESET` cannot leave
either. A CPC reset does **not** leave them (since 2026-11-05): the firmware also
writes `&F8FF` when `RUN"` starts a machine-code program, and leaving MIDI
mode there made `|MIDI`, `RUN"TRACKER` lose it before TRACKER played a note. If the card is still in one after a reset, `|MIDIOFF`
(MIDI, serial) or `OUT &FBEE,&FF` (echo) gets it out, and so does the card's own
reset button.

**Programs written for LambdaSpeak 3 work as they did there.** Since
2026-11-05 every control byte LambdaSpeak 3 defines means what it meant --
`&E8` is confirmations off, `&EA` blocking speech -- except `&C7`, the
short-getter handshake here and the HAL 9000 quote there; `&C5`, `&C6`,
`&EA` and `&EB` are accepted but not acted on, and `&C8` and `&F2`-`&F4` are
unclaimed. This card's own
commands, which these RSXs send, go through `&D0`. The table is in
[`ls3-rom-commands.md`](ls3-rom-commands.md). The voices are numbered as
LambdaSpeak 3's chip numbered them, and in Epson mode (`&EF`) a `:-)n` in the
text switches to voice n for the rest of the line, as that chip's Epson parser
did (n is `|VOICE`'s number minus one).

**`|MIDIOFF` in any other mode is harmless.** Its `&FF` is then the card's
full reset -- back to SSA-1 SP0, speech and drums stopped -- and the card
drops the 20 behind it. It used to speak it, as allophone 20, a short "ay";
LambdaSpeak 3 never did, because its `&FF` rebooted the ATmega and lost
whatever came in the next 15 ms. A 20 within 15 ms of an `&FF` reset is now
dropped the same way, and nothing else is. Firmware before 2026-11-05 also
unplugged this ROM in that reset, while `|MIDIOFF` was still running from
it; a 464 came back by luck, and BASIC 1.1 in MAME ended up in the cassette
loader a third of the time.

**`|MIDIOFF` sends `&FF` and decimal 20**, LambdaSpeak 3's way out of serial
mode. Until 2026-11-05 it sent `&FF &20` -- 32 -- which serial mode takes as
its parity command: the card stayed in serial mode and swallowed the next
RSX's first byte. MIDI mode accepts either.

## Speech

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|SAY` | `@a$`: the text | Speaks the text in the current mode, at once. | `\|DECTALK` first. Sends the text and `&0D`, no mode byte. |
| `\|SPO` | `@a$`: the text | Speaks the text through the card's own letter-to-sound and the SP0256 (in `\|EMUSSA1` and `\|EMUDK`, DECtalk speaks the allophones). | `&D0 &40 0`, the text, `&0D`. Then waits, at most two seconds, for the card to go ready. |
| `\|PHON` | `@a$`: the text; optionally `@b$` to receive them | Turns the text into allophones instead of speaking it. With `@b$`, for a program: they go into `b$`, one character each, and `LEN(b$)` is the count -- `ASC(MID$(b$,i,1))` is the i-th. Without it, they are printed. | `&D0 &41 0`, the text, `&0D`, then the ROM reads `&AA`, the count and the allophones. Make `b$` first with `b$=SPACE$(100)` -- it must not be a literal in the program, which would be overwritten; too short and the rest are dropped, with a message. Needs a mode that answers at `&FBEE` (SSA-1, DECtalk, Epson); in a DK or MIDI mode it says the card is not answering and leaves `b$` empty. |
| `\|FLUSH` | none | Speaks what is buffered now. | `&DE`. |
| `\|STOP` | none | Stops the speech. | `&DF`. |
| `\|SPSCREEN` | none, or `x1,y1,x2,y2` | Reads the text screen aloud: all of it, or that window. | Coordinates 1-based and inclusive, as `LOCATE`. Selects DECtalk (`&EE`). A blank row is a pause. |

## Modes

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|DECTALK` | none | DECtalk mode: text, with DECtalk's inline commands. | `&EE`. Needed before `\|SAY`. |
| `\|SSA1` | none | SSA-1 mode on the SP0256 emulation: the power-up mode. | `&E2`. LS3.ROM's `\|SSA1` sends `&ED`; with both ROMs armed, whichever the CPC finds first runs. |
| `\|DK` | none | DK'tronics mode on the SP0256 emulation. | `&E1`. No command that reads a reply works in this mode -- see below. |
| `\|EMUSSA1` | none | SSA-1 allophones, spoken by DECtalk. | `&ED`. |
| `\|EMUDK` | none | DK'tronics allophones, spoken by DECtalk. | `&EC`. No replies here either -- see below. |

**In the two DK'tronics modes the card does not answer at `&FBEE`.** A
DK'tronics synthesiser lives at `&FBFE` and has nothing at `&FBEE`, and the
card copies that exactly, as LambdaSpeak 3 did: software that finds a
synthesiser at both addresses decides the hardware is wrong. But every reply
the ROM reads comes back through `&FBEE`, so in `|DK` and `|EMUDK` nothing
that reads a value from the card can work: `|VERSION`, `|MODE`, `|TEMP`,
`|TIME`, `|DATE`, `|BIGCLOCK`, `|PCINFO` and the five flash disc commands.
The flash disc commands say so -- `The card is not answering.`, then
`In MIDI mode? |MIDIOFF first.` and `In DK mode? |SSA1 first.` A CPC reset
does not leave DK mode, so do what needs a reply in an SSA-1 mode, then
switch:

```
|SSA1
|LOADFLASHDISC,30
|DK
RUN"DISC
```

## Settings

The value is the low four bits of the control byte, and 0 selects the default.

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|VOLUME` | `n`: 0-15 | Sets the speech volume. | `&A0`+n. 0 is the default. |
| `\|VOICE` | `n`: 0-9 | Sets the DECtalk voice: 1 Paul, 2 Harry, 3 Betty, 4 Ursula, 5 Dennis, 6 Kit, 7 Frank, 8 Rita, 9 Wendy; 0 the default, Paul. | `&B0`+n. LambdaSpeak 3's numbering, its chip's. |
| `\|RATE` | `n`: 0-15 | Sets the speaking rate. | `&90`+n. 0 is the default. |
| `\|FLUSHDELAY` | `n`: 0-15 | Sets the flush delay. | `&80`+n. 0 is the default. |

## Reading values

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|VERSION` | `@v%`, or none | Reads the firmware version: 100 on this card. | `&C9`. With no parameter it prints the value. |
| `\|MODE` | `@m%`, or none | Reads the mode number. With no parameter, prints the mode's name and the LED bar pattern. | `&CF`. Says so when the mode cannot be read. |
| `\|TEMP` | `@t%`, or none | Reads the temperature in degrees C. | `&D2`. With no parameter it prints the value. |

`|MODE` numbers the modes 0 SSA-1 SP0, 1 DK SP0, 2 SSA-1 emu, 3 DK emu,
4 Amdrum, 5 LambdaDrum, 6 MIDI, 7 drum arm, 8 serial, 9 echo, 10 LED,
11 DECtalk, 12 Epson. In a mode that eats every byte -- MIDI, serial,
echo -- no getter can run; `|MIDIOFF` leaves the first two, `&FF` the third.
LambdaDrum lets control bytes through, so getters work there. In the
DK'tronics modes the card is silent at `&FBEE`, so no getter can run there
either -- see *Modes*; `|SSA1` first.

## Clock

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|SAYTIME` | none | Speaks the time. | `&DD`. |
| `\|SAYDATE` | none | Speaks the date. | `&DC`. |
| `\|SAYTEMP` | none | Speaks the temperature. | `&D1`. |
| `\|TIME` | `@h%,@m%,@s%`, or none | Reads hours, minutes and seconds. With no parameters, prints `hh:mm:ss`. | `&D3`, `&D4`, `&D5`. |
| `\|DATE` | `@y%,@m%,@d%,@w%`, or none | Reads year, month, day and weekday. With no parameters, prints e.g. `2026-10-28  Wed`. | `&D6`-`&D9`. The year is two digits; weekday 1 is Monday. |
| `\|SETTIME` | `h,m,s`: hours, minutes, seconds | Sets the time. | `&DB`, then hours, minutes, seconds. |
| `\|SETDATE` | `y,m,d,w`: year, month, day, weekday | Sets the date. | `&DA`, then year, month, day, weekday. Year two digits (26 is 2026); weekday 1 is Monday. |

## MP3 and serial

The MP3 module hangs off the card's UART. Each MP3 command sends `&F1`
(serial mode), selects direct mode and 9600 baud, then an eight-byte YX5300
(Catalex) frame, with no checksum -- so it leaves the card in serial mode, and `|MIDIOFF` gets it out.

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|MP3` | `n`: the track | Plays track n. | YX5300 command 3. Only the low byte of n is sent. |
| `\|MP3STOP` | none | Stops playback. | YX5300 command &16. |
| `\|MP3PAUSE` | none | Pauses playback. | YX5300 command &0E. |
| `\|MP3NEXT` | none | Plays the next track. | YX5300 command &01. |
| `\|MP3PREV` | none | Plays the previous track. | YX5300 command &02. |
| `\|MP3VOL` | `n`: 0-30 | Sets the MP3 volume. | YX5300 command &06. |
| `\|SERIAL` | `baud`: a rate index, 0-15 | Enters serial mode and sets the line rate. | `&F1`, then serial-mode command 30 and the index. 2 is 9600, 6 is 31250. `\|MIDIOFF` leaves. |

## MIDI

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|MIDI` | none | Ultimate MIDI Card emulation: every byte goes out of the MIDI port at 31250 baud. | `&D0 &42 0`. Both ports decoded, so MIDI IN reads back. `\|MIDIOFF` leaves. |
| `\|MIDISER` | none | LambdaSpeak 3's serial MIDI: serial mode at 31250 baud. | `&F1`, direct mode, baud index 6. `\|MIDIOFF` leaves. |
| `\|MIDIOFF` | none | Leaves MIDI or serial mode. | `&FF`, then 20 decimal. In any other mode it resets the card, silently -- see above. |
| `\|MIDINOTE` | `chan` 1-16, `note` 0-127, `vel` 0-127, optional `frames` 0-255 | Sends a Note On. With `frames`, holds it that long (1/50 s each), then sends the Note Off. | `\|MIDI` first. Velocity 0 is the Note Off. Values over 127 are masked, not rejected. |
| `\|MIDIPANIC` | none | Sends All Notes Off (controller 123) on all sixteen channels. | `\|MIDI` first. |
| `\|MIDIPROG` | `chan` 1-16, `instr` 1-128 | Sends a Program Change: the General MIDI instrument. | `\|MIDI` first. Once per phrase, not per note. |
| `\|MIDICC` | `chan` 1-16, `cc` 0-127, `value` 0-127 | Sends a Control Change. | `\|MIDI` first. 7 is volume, 10 pan, 64 sustain, 1 modulation, 123 All Notes Off. |
| `\|MIDIPIANO` | optional `instrument` 1-128, `channel` 1-16 | Plays the CPC keyboard out of the MIDI port; a note lasts as long as its key is held. | Selects MIDI itself and leaves it on exit. MODE 2. f4/f6 instrument, f7/f9 channel, f0 all off. SPACE or ESC leaves. |

## PlayCity

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|PLAYCITY` | `n`: 1 on, 0 off | Switches the PlayCity emulation on or off. | `&D0 &43` n. Use 0 when real PlayCity hardware is in the chain. |
| `\|PCINFO` | none | Prints on or off, the clock, and whether anything has played. | `&D0 &44 0`, read as a getter. |
| `\|PCCLOCK` | `i`: 0-15 | Sets the PSG clock. 1 is the CPC's 1 MHz. | An `OUT` to `&F880`, not a card command. The chips power up at 2 MHz, and no index selects that again; a CPC reset does (`&F8FF` resets the chips). |
| `\|PCOFF` | none | Silences both chips and keeps the clock. | `&D0 &43 2`. |
| `\|PCREG` | `chip` (0 left, else right), `reg`, `val` | Writes one PSG register. | `OUT`s to `&F988`/`&F888` (left) or `&F984`/`&F884` (right). |
| `\|PCNOTE` | `chip`, `ch` 0-2, `period` (12 bits), `vol` 0-15 | Plays a tone without the register arithmetic. | Period as the CPC's `SOUND`: 239 is middle C at the CPC clock. Rewrites register 7, so only this tone stays enabled on that chip. |

## Rhythm

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|DRUM` | `v`: voices, 1-8 | LambdaDrum note mode: samples pitched to a note, with a velocity. | `&C1` + v. Then `\|HIT,ch,sample,note,velocity`; the sample is 1-based. |
| `\|DRUMHZ` | `v`: voices, 1-8 | LambdaDrum rate mode: samples played at a rate given as Hz/125. | `&C0` + v. Then `\|HIT,ch,page,pages,rate`. |
| `\|DRUMOLD` | `c`: channels, 1-4 | LambdaSpeak 3's drum mode. | `&FA`-`&FD`; 0 counts as 1. Then `\|HIT,ch,page,pages,speed`. |
| `\|AMDRUM` | none | Amdrum emulation: 8-bit PCM written to `&FFxx`. | `&E3`. |
| `\|HIT` | `ch`, `a`, `b`, `c`: each 1-255 | Fires one drum. What `a`, `b` and `c` mean depends on the drum mode. | A drum mode first. Each value follows a 0, so none may be 0. In every drum mode but `\|DRUM` (note mode), channel 8 speaks allophone `a`. |

Leave a drum mode with `|RESET`.

## PCM samples

A page is 512 bytes.

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|PCMUP` | `page`, `n` pages (at most 127), `addr` | Copies n pages from RAM at addr into the sample store. | `&F9`. More than 127 pages takes a second call. |
| `\|PCMGET` | `page`, `n` pages (at most 127), `addr` | Reads n pages from the store into RAM at addr. | `&F7`. Writes RAM: `MEMORY &3FFF` first. Refuses a transfer that would reach `&C000`. |
| `\|PCMPLAY` | `page`, `n` pages, `rate` | Plays pages already in the store. | Rate is Hz/125: 128 is 16 kHz. Leaves the card in rate mode (`&C0`), one voice. |
| `\|PCMERASE` | none | Erases the sample store. | `&F8`. |
| `\|PCMTEST` | none | Plays the gong from the boot greeting, synthesised on the card. | `&C2`. Needs no uploaded kit and no DECtalk. |
| `\|PCMDEF` | `sample`, `page`, `pages`, `rate`, `root` | Tells note mode where a sample is, its native rate and its root note. | Selects note mode (`&C1`, 8 voices). Rate is Hz/125; root a MIDI note, 60 is C4. Kept in the card's flash. |
| `\|PIANO` | optional `sample` (default 1) | Plays a PCM sample from the CPC keyboard, polyphonically. | `\|PCMDEF` first, or nothing sounds. MODE 2. Cursor keys transpose. SPACE or ESC leaves, to the power-up mode. |

## ROM slots

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|ROMUP` | `slot` 0-7, `addr` | Writes 16 KB from RAM at addr into a ROM slot. | `&F6`. Cannot write the slot it runs from. New RSXs appear only after a CPC reset; a silent slot needs `\|ROMNUM`. |
| `\|ROMNUM` | `slot` 0-7, `number` | Sets the ROM number a slot answers to; 255 silences it. | `&D0`. Changing the ROM map under a running CPC can crash it. Reset the CPC afterwards. |

## Flash discs

The card keeps up to 54 disc images in flash; the drive holds a working copy
of one of them, which a power cut loses until it is saved. All five commands
first check that the card is answering. In MIDI, serial or echo mode it is
not, nor in the DK'tronics modes, and they print:

```
The card is not answering.
In MIDI mode? |MIDIOFF first.
In DK mode? |SSA1 first.
```

From MIDI or serial mode, `|MIDIOFF`; from `|DK` or `|EMUDK`, `|SSA1` --
then load the disc, then `|DK` again for a DK'tronics game.

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|LOADFLASHDISC` | `n`: 1-54 | Puts flash disc n in the drive, and waits for it. | `&D0 &81 n`. If the drive's disc has changed, it goes back to its slot first and the command returns at once. |
| `\|SAVEFLASHDISC` | `n`: 1-54 | Saves the drive's disc into slot n. | `&D0 &82 n`. Runs in the background; `\|FLASHDISCS` shows when it is done. |
| `\|FLASHDISC` | none | Saves the drive's disc back to the slot it came from. | `&D0 &82 0`. Runs in the background. A disc from the PC has no slot: use `\|SAVEFLASHDISC,n`. |
| `\|FLASHDISCS` | none | Lists the slots, the disc in the drive, and how far a job has got. | Pages: SPACE for more, ESC stops, SPACE held holds. Pauses a save harmlessly. |
| `\|ERASEFLASHDISC` | `n`: 1-54 | Deletes flash disc n and frees every slot it used. | `&D0 &84 n`. Asks first; only Y erases. Runs in the background. The drive is not touched. |
| `\|DDI1` | `[slot]`: 0-7 | The DDI-1 world: the drive at `&FB7E`, the DOS in `slot` (AMSDOS, Parados) as ROM 7, then resets the CPC. Also switches off any other slot at ROM 7 and a VDOS that `\|VORTEX` armed, and turns the drive on (`GO`). | `&D0 &8C n`. The slot is remembered, so it is named once -- with a checksum: if the ROM in it has changed since, a plain `\|DDI1` asks for the slot again. **The slot is not checked for a DOS**: any ROM in it becomes ROM 7. **No real DDI-1 fitted**, or both drive the bus. Refused by the 664/6128 build. What it says: below. |
| `\|VORTEX` | `[slot]`: 0-7 | The Vortex world: the drive at `&FBF6`, as a Vortex F1-S/D, the DOS in `slot` (a VDOS that looks there) as ROM 7, then resets the CPC. Also switches off any other slot at that ROM number and the DOS that `\|DDI1` armed, and turns the drive on (`GO`). | `&D0 &8C n`. Remembered and checked like `\|DDI1`'s, and likewise not checked for a DOS. **Not with a real DDI-1 fitted**: it would put VDOS at 7 beside the DDI-1's own ROM. There, arm VDOS at a ROM below 7 and switch with `\|ROMNUM` and a reset -- `docs/disc-emulation.md`, *A real DDI-1 beside the card's Vortex drive*. On a 664/6128 the slot gets a free number below 7. `docs/disc-emulation.md`, *The Vortex drive*. FutureOS then sees the drive as E (desktop SPACE, then E): `docs/futureos.md`. |
| `\|DSKCOPY` | none | Copies the disc in the card's drive onto a real disc in drive A, track by track and in any format: each track formatted with the source's sector ids, written, and read back. Asks Y/N first; ESC between tracks stops it. | Runs the engine of `DSKCOPY.BAS` from RAM `&4000`-`&57FF`. The card's drive must be at `&FBF6` (the 664/6128 firmware, or `VX`) and drive A on the machine's own controller at `&FB7E` -- a 664 or 6128's drive, or a 464's real DDI-1; it checks both first. **Formats the disc in drive A.** `disk/README.md`, *DSKCOPY*. |

On the **CPC 664/6128 firmware** the library is off -- the machine's own
drive is the drive -- and all five say `No flash discs in this firmware.`
instead.

**What `|DDI1` and `|VORTEX` say.** When the switch is made:

```
DDI-1: drive at &FB7E, DOS in slot 4
Resetting...
```

(`Vortex: drive at &FBF6, DOS in slot n` for `|VORTEX`), and about 1.4
seconds later the CPC resets into the new DOS. Otherwise nothing changes, and
it prints one of these:

| Message | Why |
| --- | --- |
| `Which slot holds that DOS? Name it once: \|VORTEX,slot or \|DDI1,slot` | No slot was named and none is remembered -- or the ROM in the remembered slot has changed since (re-flashed, or another ROM put in that slot). Name the slot. |
| `No ROM in that slot.` | The slot is empty, or what is in it is not a ROM. |
| `Slots are 0-7.` | A slot number of 8 or more. |
| `Not on a 664/6128: &FB7E is the machine's own drive.` | `\|DDI1` on the 664/6128 firmware. |
| `No ROM number 1-6 free for it.` | `\|VORTEX` on the 664/6128 firmware, with every number from 1 to 6 taken. |
| `This firmware has no \|VORTEX.` | The card's firmware is older than its ROM: update the firmware. |
| `Bad parameter count.` | More than one parameter. |
| `The card is not answering. ...` | As above: `\|MIDIOFF` or `\|SSA1` first. |

**Name the right slot.** Neither command checks that the slot holds a DOS:
whatever ROM is there becomes the DOS ROM -- ROM 7, on a 464 -- and the DOS
that was there is switched off. If you mistype it, the CPC restarts with that ROM at 7 and no disc DOS;
if BASIC comes up, `|DDI1` (or `|VORTEX`) with the right slot puts it back.
If the CPC does not start, switch that slot off in the loader's *ROM slots*
tab -- `docs/disc-emulation.md`, *Which setup do you have?*

## Other

| Command | Parameters | What it does | Notes |
| --- | --- | --- | --- |
| `\|RESET` | none | Puts the card back in the power-up mode, SSA-1 SP0. | `&E2`, not `&FF`. Clears the text and allophone buffers; keeps ROM slots, samples, settings. In MIDI or serial mode, `\|MIDIOFF` first (or the card's reset button). |
| `\|LED` | `n`: 0-255 | Shows a byte on the LED bar until the next mode change. | `&F0` + n. |
| `\|BUSLED` | `n`: 0 off, else on | Turns off or on the blink of the two activity LEDs on every access to the speech ports. | `&D0 &45` n. The same LEDs are also the emulated drive's light -- READ and WRITE while a sector moves -- and that is never switched off, so a `CAT` still flickers them. `\|RESET` does not bring the blink back; a power cycle does. |
| `\|LSECHO` | none | Echo-byte mode: every byte written to `&FBEE` goes to the LED bar. | `&C4`. Swallows every byte until `&FF` (`OUT &FBEE,&FF`), or the card's reset button. |
| `\|BIGCLOCK` | none | Shows the time in big digits, with the date and temperature under it. | MODE 2. SPACE speaks the time, date and temperature; Q quits. |
| `\|LSINFO` | none | Prints the firmware and ROM versions and the credits. | MODE 2. |
| `\|LSAIHELP` | none | Prints the command list, a page at a time. | MODE 2. Any key turns the page. |
| `\|LSHELP` | none | The same as `\|LSAIHELP`. | LambdaSpeak 3's name. With LS3.ROM armed too, whichever ROM the CPC finds first answers. |

## Examples

All of these run on BASIC 1.0.

### Speak a line with DECtalk

```
10 |DECTALK
20 a$="Hello from the Amstrad."
30 |SAY,@a$
40 b$="This line is spoken by DECtalk."
50 |SAY,@b$
```

`|DECTALK` comes first because `|SAY` sends only the text. To read what a
program has printed instead, `|SPSCREEN,1,1,40,5` speaks the top five rows of
a MODE 1 screen.

### Turn text into allophones in a program

```
10 |SSA1
20 a$="HELLO"
30 b$=SPACE$(100)
40 |PHON,@a$,@b$
50 PRINT LEN(b$);"allophones:";
60 FOR i=1 TO LEN(b$):PRINT ASC(MID$(b$,i,1));:NEXT:PRINT
70 FOR i=1 TO LEN(b$):WHILE INP(&FBEE) AND 64:WEND:OUT &FBEE,ASC(MID$(b$,i,1)):NEXT
```

`|PHON` runs the card's letter-to-sound rules and puts the result into `b$`,
one allophone per character: `5 allophones: 27 7 45 53 4` for HELLO. Line 70
speaks them the way SSA-1 software does, one allophone at a time, waiting
while bit 6 of the status says the chip cannot take another -- so the codes
can be changed first, stretched, or timed to something on the screen, which
is what the vector head does with them.

`b$` has to exist, long enough, in string space -- `SPACE$` makes it so. A
`b$="..."` literal would point into the program itself, and `|PHON` would
overwrite the program. If the card does not answer -- a DK'tronics or MIDI
mode -- `|PHON` says so and `LEN(b$)` is 0. `|PHON,@a$` alone prints them.

Use `WHILE ... WEND` rather than `WAIT &FBEE,64,64` on BASIC 1.0: in MAME's
464 the three-argument `WAIT` never returned, while `INP` read the same port
correctly -- the inversion argument is parsed after the port is loaded into
BC.

The exchange underneath is `OUT &FBEE,&D0:OUT &FBEE,&41:OUT &FBEE,0`, the
text, `13`, then `INP(&FBEE)` until it reads `&AA`, then the count and the
allophones; [`read-triggered-handshake.md`](read-triggered-handshake.md)
has it in BASIC.

### Read the time and date into variables

```
10 h%=0:m%=0:s%=0
20 y%=0:mo%=0:d%=0:w%=0
30 |TIME,@h%,@m%,@s%
40 |DATE,@y%,@mo%,@d%,@w%
50 PRINT "Time";h%;m%;s%
60 PRINT "Date";2000+y%;mo%;d%;"weekday";w%
```

The variables are created first, and they are integers. At the keyboard,
`|TIME` and `|DATE` on their own print the same thing.

### Set the clock

```
|SETTIME,21,30,0
|SETDATE,26,11,5,4
|DATE
```

The year is two digits and the weekday counts from Monday, so this is
Thursday 2026-11-05; `|DATE` prints `2026-11-05  Thu`.

### Load a flash disc, and save it back

```
|FLASHDISCS
|LOADFLASHDISC,3
CAT
```

`|FLASHDISCS` shows what the slots hold, and `|LOADFLASHDISC,3` puts disc 3 in
the drive. Anything saved to it lives only in the drive's copy until
`|FLASHDISC` writes it back to slot 3, in the background; `|FLASHDISCS` says
when that is done.

### Play a phrase over MIDI

```
10 |MIDI
20 |MIDIPROG,1,20
30 FOR n=60 TO 72
40 |MIDINOTE,1,n,100,10
50 NEXT
60 |MIDIOFF
```

`|MIDI` first, because `|MIDINOTE` writes MIDI bytes and nothing else.
Instrument 20 is the Church Organ, and each note is held for ten frames,
a fifth of a second. `|MIDIOFF` leaves MIDI mode at the end.
