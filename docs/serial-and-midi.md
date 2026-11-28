# Serial mode, the MP3 module, and MIDI

These are one feature, not three. LambdaSpeak 3 has no MP3 command group and
no MIDI command group, because it does not need them: the MP3 module is a
UART device, MIDI is a UART at 31250 baud, and serial mode already speaks to
whatever is on the port.

**The firmware therefore has no idea what an MP3 module is**, which is what
makes the part replaceable. The frames come from the CPC; `&F1` is a
transparent byte pipe. The module only has to be the chip the CPC-side
software already talks to — the **YX5300**, which Catalex sold as *Serial
MP3 Player v1.0* and which many others now clone unchanged. A DFPlayer Mini
is the YX5200 and its frame carries two checksum bytes the YX5300's does
not; see `docs/board.md`.

That is worth stating plainly, because it is easy to plan a MIDI subsystem
before noticing that `&FF 30 6` is all it takes. (LambdaSpeak 4 does add one
MIDI mode, `&D0 &42 0`, for software written for the Ultimate MIDI Card --
below.)

## Serial mode is a command language

Entered with `&F1`. Inside it, `&FF` introduces a command and `&FF &FF` sends
a literal 255 — so the whole byte range stays available as data. The reply
protocol is the value, then 0, then 32; there is no 255 synchronisation byte
here, unlike the clock's getters, because a received serial byte can
legitimately be 255.

| | |
|---|---|
| `&FF 1 x` | transmit x directly |
| `&FF 2` | flush the buffer to the port |
| `&FF 3` / `4` | bytes waiting, low and high byte |
| `&FF 5` | is the buffer full |
| `&FF 6` | empty the buffer |
| `&FF 7` | is anything unread past the cursor |
| `&FF 8` / `9` | read at the cursor, with and without advancing |
| `&FF 10` | realtime monitor, receive |
| `&FF 11 lo hi` / `12` / `13` | move the read cursor |
| `&FF 14` | is direct mode on |
| `&FF 16` / `17` | direct mode on and off |
| `&FF 20` | leave serial mode |
| `&FF 30 n` | baud, by index |
| `&FF 31/32/33` | width, parity, stop bits |
| `&FF 50` | realtime monitor, receive and transmit |

Send and receive share one 524-byte buffer, and it overflows by design.

## The baud table

| index | baud | | index | baud |
|---:|---:|---|---:|---:|
| 0 | 2400 | | 8 | 57600 |
| 1 | 4800 | | 9 | 76800 |
| 2 | 9600 (default) | | 10 | 115200 |
| 3 | 14400 | | 11 | 208333 |
| 4 | 19200 | | 12 | 250000 |
| 5 | 28800 | | 13 | 312500 |
| **6** | **31250 — MIDI** | | 14 | 416667 |
| 7 | 38400 | | 15 | 625000 |

## MIDI in as a sampler

This is the one genuinely new part. `&FF 10` or `&FF 50` at baud index 6
means realtime MIDI, and at that rate incoming note-on messages play
LambdaDrum samples directly — the CPC does not have to be involved at all,
and can be doing something else or nothing.

There is no control byte for this, because none is free: of LambdaSpeak 3's
whole range only `&F6`, `&D0`, `&C4`, `&C1` and `&C0` were unassigned and all
five are now spent. None is needed either — asking for realtime pass-through
at MIDI baud says clearly enough what the port is for. (What this card adds
now goes behind `&D0` instead, as `&D0 &40`-`&45`, with room after them.)

The MIDI channel picks the sample and the velocity scales the voice, so a
keyboard split across channels plays a kit. Note-on with velocity 0 is
treated as note-off, which is what most keyboards actually send; samples are
one-shot, so note-off has nothing to do.

```sh
cd sp0256/host && make
./drum_demo /tmp/midi.wav --midi
```

## The hardware

One UART, as on LambdaSpeak 3, shared four ways: `J4` for the MP3 module,
`J2` for an FTDI cable, and the two MIDI sockets. Which one is fitted is a
board decision, not a firmware one, since the protocol only ever exposes a
single serial mode. **There is no GPIO left for a second UART** — 47 of the
48 are used, and the 48th, GP47, is the module's PSRAM chip select. See
`docs/board.md`.

`J4` runs from +5 V, so the module's TX comes back through `R21`/`R22`
rather than straight into GP31, which is not 5 V tolerant. Its audio reaches
the card on `J8`, a 3.5 mm socket, and from there both the CPC's SOUND pin
and the line out. All of that is `docs/board.md`'s business, not the
firmware's.

MIDI in needs an optocoupler — a **6N137**, on the card's +3.3 V rail with
pin 7 (its enable) open and its output pulled up to +3.3 V by `R20` — and
MIDI out two resistors. That is the entire interface, with no breakout
board, which is what was asked for. 3.3 V is below the 6N137's 4.5 V
minimum, and it works; see `docs/board.md`, *MIDI, and what shares the
UART*.

## One thing corrected, which never mattered

LambdaSpeak 3's stop-bit configuration is inverted: asking for one stop bit
sets `USBS0`, which selects two, and asking for two clears it. Its own
comments next to the code say "1 stop bit" against the two-stop case.

It has no observable effect, which is why nobody noticed and why MIDI worked
regardless. The AVR's `USBS0` selects the number of stop bits **the
transmitter inserts**; the datasheet says the receiver ignores it entirely.
So on receive the setting does nothing at all, and on transmit an extra stop
bit is just one more bit-time of idle line -- 32 us at MIDI baud -- which
every receiver tolerates, since all it needs is the line high before the next
start bit. The only way round it could bite is a device that genuinely
requires two stop bits, and almost nothing does.

This version sets what was asked for, but as tidiness rather than a fix.

## Driving MIDI the way the Ultimate MIDI Card does (`&D0 &42 0`)

LambdaSpeak 3's serial mode can carry MIDI, but the software people already
have does not use it.
[TRACKER/CPC](https://github.com/lambdamikel/BluePillCPC/tree/main/cpc/tracker)
and the [tablature composer](https://github.com/lambdamikel/tab-composer-cpc)
drive the **Ultimate MIDI Card**, Michael's own
[BluePillCPC](https://github.com/lambdamikel/BluePillCPC) design -- and that
card sits on the same two addresses this one does:

| | Ultimate MIDI Card | |
| --- | --- | --- |
| `&FBEE` write | a MIDI byte, straight out at 31250 baud | `ultimate-midi.c`, `WRITE PB6` |
| `&FBEE` read | the next buffered MIDI **IN** byte | `midi_in[read_cursor]` |
| `&FBFE` read | whether a byte is waiting | `byte_avail` |

So MIDI mode -- `&D0 &42 0`, or `|MIDI` -- makes this card answer the same
way, and that software can drive it with no second card in the machine. (It
was the single byte `&EA` until 2026-11-05; LambdaSpeak 3 programs send `&EA`
for "blocking speech on", and landed in MIDI mode.)

**Pacing is the caller's job, and deliberately so.** A MIDI byte owns the wire
for 320 us at 31250 baud and no FIFO changes that. `midi.asm` waits 308 us
after every byte, with a comment recording why: TRACKER's first CPC version
sent them 98 us apart, 88% of bytes too fast, and the ones lost were program
changes -- so a channel that lost one stayed on Acoustic Grand Piano. Michael
heard piano on track 2 of BOOGIE on a real 6128. The card's only duty is not
to drop anything.

**No single byte can leave the mode.** Every value from 0 to 255 is legal
MIDI -- `&FF` is System Reset -- so no byte can mean "stop being a wire".

A *sequence* can, though, and this takes the same one serial mode uses:
**`&FF 20`** -- 255 and then decimal 20, as LambdaSpeak 3 writes it and
every program on the demo disc sends it (`OUT &FBEE,255:OUT &FBEE,20`). That
is safe because System Reset carries no data, so no stream sends `FF 14` in
practice (a real-time byte may legally fall between a running status's data
bytes, so it is not strictly illegal), and it costs no real song a byte. The
`&FF`
still goes out of the UART -- resetting the devices on the wire is a fair
parting gesture -- and only the 20 is swallowed.

`&FF &20` -- hex, 32 -- leaves MIDI mode as well. That is what this escape
was first built for, because the ROM's `|MIDIOFF` sent `#20`, and in serial
mode 32 is the parity command, which takes the next byte as its argument. So
until 2026-11-05 `|MIDIOFF` did not leave serial mode at all: the card stayed
in it, the next RSX's first byte became the parity, and `|FLASHDISCS` said
the card was not answering. `|MIDIOFF` sends 20 now, and MIDI mode accepts
both so an older ROM still gets out.

Without it `|MIDIOFF` did not work: it sends exactly those two bytes and both
went out of the UART, so the card stayed in MIDI mode. Every later byte went
out too, which meant no getter could run -- and that is why `|MODE` once
answered "12, Epson" from MIDI mode. One missing escape, two commands broken,
and the mode report dressing the failure up as an answer.

**A CPC reset does not leave it -- deliberately, since 2026-11-05.** For a day
it did: the card is USB-powered, so it stays in MIDI mode through a reset of
the CPC, and the next boot's `&E4` went out as a MIDI byte; so the `&F8FF`
written at boot was made to leave MIDI and serial mode. But the firmware
writes `&F8FF` when `RUN"` starts a machine-code program too (`&05E9` and
`&061C` in the 464's ROM, logged in MAME), and `|MIDI`, `RUN"TRACKER` then put
the card back in SSA-1 SP0 before TRACKER had sent a note: its MIDI came out
as SP0256 noise, a Program Change on channel 3 (`&C2`) as the card's chime
and Start (`&FA`) as LambdaDrum. Tab Composer 2.0 the same. So after a reset
in MIDI or serial mode, `|MIDIOFF` -- or the card's reset button. The flash
disc commands say so when they find the card there.

### MIDI IN, and the per-port status it needed

The Ultimate card answers its two addresses differently: `&FBFE` says whether
a byte is waiting, `&FBEE` hands it over and drops it. This card could not do
that, because one status byte was computed and filled into **every** read
responder, so `&FBEE` and `&FBFE` always answered alike.

They no longer do. `ls4_proto_status_at()` takes the address and
`cpc_bus_poll()` computes one byte per port. Every mode but MIDI returns the
same value for all three, which is checked in `proto_test` -- the SSA-1
handshake depends on it and nothing about it changed.

Consuming the byte is the read-triggered handshake again: a read of `&FBEE`
calls `ls4_proto_read_event_at()`, which advances the cursor, and a read of
`&FBFE` deliberately does not, so a caller may poll the flag as hard as it
likes. The buffer holds 128 bytes -- 41 ms of a saturated cable -- and drops
the newest when full, as the original does; MIDI has no flow control, and
overwriting the oldest would scramble a note stream rather than shorten it.

**Two things fell out of this that are worth knowing.**

The FIFOs are kept deep rather than one byte at a time, which is how a
download streams. A sequence served one byte at a time can starve, and a
starved read serves the low byte of the port address: `&FE` for `&FBFE`,
which a caller polling "is a byte waiting" reads as *yes*, and `&EE` for
`&FBEE`, which is a Channel Pressure status byte in the middle of someone's
note stream. The deep FIFO cannot starve. What it can do is hand over one
stale copy in the ~10 us before the loop comes round (4.43 us when this was
written; `disc-emulation.md`, *What the main loop can be asked to do*), and
the CPC cannot get back there that fast -- `IN A,(C)` alone is 3 us on a
gate-array-stretched 464, and a poll-then-fetch pair is twice that. That
conclusion was drawn at 4.43 us and wants re-measuring at ~10.

And clearing a TX FIFO takes the RX FIFO with it, which used to be free:
`read_event()` was a no-op outside `read_pending()` by definition, so the most
a clear could cost was an activity blip. MIDI broke that -- a read of `&FBEE`
*is* what drops the byte, and it arrives outside `read_pending()`. A clear
that swallowed one would hand the CPC the same MIDI byte twice. So the clear
path now drains first and recomputes the status if the drain turned anything
up.

## Playing MIDI from BASIC

Everything above is bytes on a wire. Four RSX commands put it within reach of
a BASIC program, and `|MIDIPIANO` within reach of the keyboard:

| | |
|---|---|
| `\|MIDINOTE,chan,note,velocity[,frames]` | one note; velocity 0 is the Note Off |
| `\|MIDIPROG,chan,instrument` | Program Change, 1-128 as the GM chart numbers them |
| `\|MIDICC,chan,controller,value` | any Control Change -- 7 volume, 10 pan, 64 sustain |
| `\|MIDIPANIC` | Controller 123 on all sixteen channels |
| `\|MIDIPIANO[,instrument[,channel]]` | the CPC's own keys, played out of the port |

```basic
|MIDI
|MIDIPROG,1,20          Church Organ on channel 1
|MIDINOTE,1,60,100      middle C, on -- and it STAYS on
|MIDINOTE,1,60,0        off
|MIDINOTE,1,64,100,25   on, half a second, off, in one command
|MIDIOFF
```

**`|MIDI` first**, exactly as `|DRUM` comes before `|HIT`: the mode belongs to
the card, not to the command. Having each command send `&D0 &42 0` itself is
the obvious idea and does not work -- inside MIDI mode `&D0` is not a control
byte at all, it is Channel Pressure on channel 1, and the byte behind it would
be eaten as its value. Outside MIDI mode the cost of forgetting is that a status
byte lands in the card's `&8x`-`&Bx` parameter groups (`&90` sets the speech
rate) and the data bytes behind it are spoken as allophones. `|RESET` recovers.

The instrument is deliberately **not** a parameter of `|MIDINOTE`. A Program
Change is its own message and belongs once per phrase rather than once per
note; sent with every note it reloads the patch between the notes of a chord,
and plenty of modules click or cut the release when they do.

`|MIDINOTE`'s optional duration is in frames, and getting it right exposed a
fault in code that was already shipping: **`MC WAIT FLYBACK` is not a frame.**
It is six instructions that wait until VSYNC is 1, so calls made in a loop
return instantly for as long as the flyback lasts and several collapse into
one. `|MIDINOTE,1,64,100,25` held its note for *thirteen* frames rather than
twenty-five. `waitframe` in the ROM lets the flyback end first, polling PPI
port B for the width of the VSYNC pulse and no longer, and still spends the
other nineteen milliseconds inside the lower ROM where nothing is fetched from
this card.

`MIDIRSX.BAS` on the demo disc exercises all of it; `emu/midipiano.lua` decodes
the stream off `&FBEE` in MAME.

### `|MIDIPIANO`, and why it reads the key matrix

`|PIANO` takes characters from the firmware's buffer, which reports presses and
never releases. A sample has its own decay, so that is enough. MIDI has none --
a note sounds from Note On until Note Off -- so a keyboard that cannot see a
release would leave every organ and string patch droning until the synth was
switched off.

So `|MIDIPIANO` reads the key matrix with `KM TEST KEY` and keeps 38 bits of
what is sounding. A note lasts exactly as long as you hold it, and a chord
releases one finger at a time. It costs 52 firmware calls a pass, about 1.4
frames, so the matrix is read some 35 times a second; the pass waits for frame
flyback, which is both where the firmware's own scanner updates that matrix and
twenty milliseconds spent in the CPC's lower ROM rather than fetching from this
card.

The numeric keypad picks the instrument -- `f4`/`f6` by one, `f2`/`f8` by eight
-- with the General MIDI name on screen. That has to come off the matrix too:
`KM READ CHAR` hands back BASIC's keypad expansions, so `f5` arrives as `5`,
indistinguishable from the `5` that is F sharp. `f7`/`f9` change channel, which
earns its key because channel 10 is the General MIDI drum kit: the same two
rows become a drum machine, one percussion instrument per note.

The CPC's matrix has no diodes, so three keys sharing rows and columns conjure
a fourth and a dense chord can sound a note nobody played. `f0` is All Notes
Off for when that leaves something hanging, and leaving the command sends it on
all sixteen channels anyway.

## Carrying MIDI the LambdaSpeak 3 way (`&F1`, baud index 6)

Both paths work, and they are not the same path. MIDI mode is for software written
for the Ultimate card. LambdaSpeak 3's own demos use serial mode:

```basic
40 OUT &FBEE,&F1        : REM serial mode
50 WAIT &FBEE,16        : REM ...and wait for READY
60 OUT &FBEE,255 : OUT &FBEE,30 : OUT &FBEE,6   : REM baud index 6 = 31250
120 OUT &FBEE,255 : OUT &FBEE,16                : REM direct mode: no buffering
200 OUT &FBEE,&90+i : OUT &FBEE,pitch : OUT &FBEE,vol
```

That is `MIDI.BAS`, `MIDIOUT.BAS` and `MIDISYN.BAS` from `LS300.DSK`, and
getting them to run turned up two faults.

**The READY byte is 16, not 32.** LambdaSpeak 3's README says both: 32 in the
prose under "Serial Mode", 16 in the table of ready indicators and in the
sentence about the listener loop. The demos settle it -- `WAIT &FBEE,16` waits
for a bit to be *set*, and `32 AND 16` is 0, so a card answering 32 hangs
those programs at line 50 forever. `MIDIMON.BAS`'s assembler says `cp 16`
outright. This card answered 32 until that was checked. The native modes
(DECtalk, EPSON) do use 32, and still do.

**A reply was advanced by the status call, not by the read.** Inside serial
mode a getter answers with a sequence -- the value, then 0, then READY -- and
`ls4_serialmode_status()` stepped it on each call. The main loop calls that
every pass, so the whole sequence went by in about 9 us whether the CPC had
read anything or not, and after the per-port change it would have gone three
times as fast again. LambdaSpeak 3 holds each step for 20 ms on slow getters.
Nothing the CPC did could reliably catch the value. The status is now a pure
report and `ls4_serialmode_read_event()` does the stepping, like every other
sequence on this card. This affects every serial getter, the MP3 ones
included, not only MIDI.

### MIDI IN the LambdaSpeak 3 way: monitor mode (`&FF 10`)

`MIDIMON.BAS` is the only specification of this that exists, and its inner
loop is:

```
.innerloop  call ina / cp 1 / jr nz,innerloop   ; poll until the status is 1
            call outa                           ; any write means "hand it over"
            call ina                            ; and here is the byte
```

So in receive-only monitor mode the status is **1** while a byte is waiting,
and a *write* is the fetch -- the CPC has nothing to send, so the write is
free to mean something else. `&FF 50` monitors both directions, where a write
has to reach the wire, so there the CPC fetches with `&FF 9` instead.
LambdaSpeak 3 draws the line in the same place.

That "reads immediately" is the sharp edge. The read responders are kept
deep, so when the write starts a reply the FIFOs still hold copies of the `1`
the CPC was polling -- and it takes whatever it finds, with no sentinel to
wait for. So `cpc_bus_poll()` now throws the deep copies away the moment a
sequence starts, rather than only topping up what is empty. The getters never
noticed this because they watch for a 255 that cannot be a stale value.

## Where the bytes actually go, and the Waveblaster question

There is one UART, `uart0` on GP30/GP31, and **GP30 is the only MIDI out this
card has.** That single pin feeds three places at once:

| | |
| --- | --- |
| `J7` pin 5, through `R15` 220R | the 5-pin DIN MIDI OUT socket |
| `J2` | the FTDI header, at logic level |
| `J4` | the MP3 module header, at logic level |

So **a Waveblaster works the same way it does on LambdaSpeak FS, and needs no
firmware at all**: wire its pin 4 (MIDI TTL) to GP30, its +5 V pins to the
card's 5 V and its ground to ground, and it sees exactly the bytes the DIN
socket sees, at the same 31250 baud. Nothing in the protocol, the mode or the
song data changes between a keyboard on the socket and an S2 on Dupont leads
-- which is why `ALFEA.BAS` and `ALFSER.BAS` on the demo disc differ only in
*mode*, not in destination. `docs/obsolete/rev2.md`, *A Waveblaster header*, has the socket pinout and the
costing for putting a proper 2x13 header on a later board; the only real
blocker there is 33 x 6 mm of contiguous space.

### Two bugs that meant none of this could ever have worked

**The wrong UART and the wrong function select.** `firmware/serial_hw.c` had
`uart1` and `GPIO_FUNC_UART`. On RP2350 GP30/GP31 carry **UART0** on
`GPIO_FUNC_UART_AUX`, funcsel 11; funcsel 2 -- what `GPIO_FUNC_UART` asks for
-- is `UART0 CTS`/`RTS` on these pins. Either mistake alone sends nothing,
with no error anywhere, and the file had both. `docs/board.md` records the
funcsel trap and `firmware/smoke/` has always done it right, which is the
catch: **everything serial-shaped ever seen working on this card was the smoke
build** -- the YX5300 obeying its transport, MIDI against a microKORG. The
real firmware's serial path had never emitted a byte. Same family as the I2C
pins: high GPIOs whose function map is not the one GP0-GP29 teaches.

**`uart_putc_raw` blocks.** It waits for room in the hardware FIFO, and it was
being called from the main loop by way of a CPC write -- the loop that
services the bus, against a write watcher whose RX FIFO is four deep with
`push noblock`. Stall it for the 320 us a MIDI byte takes and the CPC's next
writes are discarded silently. `ls4_serial_write()` now queues into a 512-byte
ring and `ls4_serial_poll()` drains it from the loop.

To be accurate about why that ring exists, because it is easy to overstate:
**song playback cannot saturate the wire.** Measured in MAME with a tap on
`&FBEE`, `MPLAY.BIN` streaming `ALF.BIN` emits its 121-byte opening burst --
a GS reset and sixteen channels of setup, all at zero time delta -- at 661 us
per byte, and its busiest single frame at 500 us, against 320 us on the wire.
Only the bytes that must sound together are bursted, so the zero-delta runs
are chords and drum hits, and the whole song is 7958 bytes over 67 seconds,
about 4% of the cable. The queue is there for **TRACKER**, which sent bytes
98 us apart in its first CPC version -- three times the wire rate, 88% of them
too fast, and the losses were program changes. A writer at that rate fills a
32-byte FIFO in 3 ms and then blocks on every byte.

### Playing a song on the demo disc

`ALFEA.BAS` plays through MIDI mode, `ALFSER.BAS` through `&F1` serial mode; both
load `MPLAY.BIN` and `ALF.BIN`. The song format is the Ultimate MIDI Card's
own, from `PLAYBACK.BAS` on `PLAYBCK1.DSK`: pairs of `[delta][MIDI byte]`,
the delta in 1/300 s ticks since the previous byte, zero meaning "with the one
before it".

`PLAYBCK1` is the unbanked set, whole songs in one file -- the later discs
split a song into 16512-byte banks, one per 16K RAM bank, and those do need a
RAM expansion. `ALF.BIN` is 15916 bytes and loads at `&2900` in base memory,
so it needs none.

Two things about the format are worth knowing before adding another song:

  * **`ALF.BIN` contains no `&FF` byte at all**, which is what lets the same
    file stream through serial mode unaltered -- there `&FF` introduces a
    command and would eat the byte after it. In MIDI mode a lone `&FF` is fine,
    because leaving takes the two-byte sequence `&FF 20` (or `&FF &20`);
    only those pairs are claimed. Check a new song for `&FF` before trusting it in `&F1`.

  * **It has no end marker either.** The original player stops on a delta of
    255 and `ALF.BIN` simply ends, so it ran off into whatever followed.
    `MPLAY.BIN` takes the end address at `&2803` instead, which BASIC pokes
    in, and that works for any song.

`tools/run_midiplay.sh` boots the disc in MAME, taps `&FBEE` and checks every
byte the CPC wrote against the song data. The pacing figures above come from
it. MAME does not emulate the card, and does not need to -- what is under
test is the player and the format. It needs MAME and the CPC system ROMs:
set `CPCROMS` to where yours are (and `MAME` if it is not on the path).

## The MP3 module on the demo disc

`MP3.BAS` is a port of LambdaSpeak 3's own, and `MP3ASK.BAS` is the query
half. There is no MP3 control byte because the YX5300 is a UART device, so
both go through serial mode and build the module's frames by hand. The ROM's
`|MP3`, `|MP3STOP`, `|MP3PAUSE`, `|MP3NEXT`, `|MP3PREV` and `|MP3VOL` do the
same from an RSX: each enters serial mode, sets direct mode and 9600, and
sends one frame:

```
7E FF 06 <cmd> <feedback> <paramH> <paramL> EF
```

Three things about writing those from the CPC are easy to get wrong.

**A literal 255 is sent as `&FF &FF`.** The frame's second byte is `&FF`, and
`&FF` is the command introducer in serial mode, so it has to be doubled.
LambdaSpeak 3's `MP3.BAS` does this and it reads like a typo until you know
why. `proto_test` checks that nine bytes in become the right eight on the
wire.

**Set the baud rate; do not inherit it.** The module wants 9600, which is
index 2 and the documented default -- but entering serial mode does *not*
reset the rate, so a program that ran `ALFSER.BAS` first leaves it at 31250
and the module hears nothing intelligible. Both programs send `&FF 30 2`.

**A reply is a sequence, and the read is what advances it.** `&FF 3` (how
many bytes are waiting) and `&FF 9` (the byte at the cursor) each answer with
the value, then 0, then READY -- one `INP(&FBEE)` per step, none skipped.

`MP3ASK.BAS` exists to tell a dead card from a dead module, and it is worth
saying what it will print: **nothing**. This module obeys every command and
transmits not one byte, to queries and to feedback-enabled commands alike;
its TX pin is decorative. `docs/board.md` has the account. That verdict was
reached with `firmware/smoke/`, which had the UART right all along, so it
stands, and the real firmware has since confirmed it: `MP3ASK.BAS` reads 0
bytes (`docs/evening-tests.md`, test 15; `docs/known-issues.md`).

## Reading a getter from BASIC, and the five attempts it took

Confirmed broken on hardware 2026-10-21, left that way overnight because the
fix looked architectural, and fixed on 2026-10-22 by a route that needs no
architecture at all.

**Working on hardware, 2026-10-22 18:20.** The protocol trace reads

    fbee*4 Wd8  fbee*4 Wd7  fbee*4 Wd6  fbee*4 Wd2  fbee*4 Wd3 ...

-- exactly four reads per getter, which is the whole stream, with zero
starved reads where there had been 21. `RTC.BAS` shows the time, advances
its seconds on `r`, and has stopped saying OUT OF RANGE.

`&DD`, `&DC` and `&D1` -- *speaking* the time, date and temperature -- work
perfectly, so the clock is usable from the CPC today. `T` on the USB console
reads the DS3231 correctly every time, BCD conversion and all. What does not
work is reading a value back into a BASIC variable. (Since fixed: that is the
2026-10-22 entry above, and `RTC.BAS` passed the 2026-11-04 regression pass in
`docs/evening-tests.md`.)

### The cause

A read of `&FBEE` is answered from a PIO TX FIFO that `cpc_bus_poll()` refills.
The CPC can read faster than that loop comes round, and BASIC makes it certain
rather than unlikely: `INP` in a polling loop and `WAIT` are both tight machine
code. When the FIFO runs dry, `pull noblock` copies X into OSR and X holds the
sampled address, so the CPC is handed `&EE` -- 238.

That is the known weakness `docs/board.md` records, and the fix it names is the
right one: **fetch the byte during the bus cycle, as the ROM responder does.**
That needs another state machine in pio0 -- a responder drives `D0`-`D7` and
`DIR`, which belong to pio0, so pio1 cannot host one -- and pio0 is full.

### What was tried, and what each attempt taught

Five attempts in one evening, each plausible, each moving the failure rather
than removing it. Recorded so nobody repeats them:

1. **`&C7` handshake, one `INP` per value.** Returned the mode's READY byte
   and starved reads: "time 32 : 238 : 238".
2. **Clear the stale FIFO when a sequence starts, keyed on `status_primed`.**
   Wrong key -- `status_primed` is false whenever the previous pass served a
   sequence, so the clear was skipped exactly when a second getter followed a
   first. Re-keyed on the pending transition, which is correct and kept.
3. **Do not advance a sequence on a starved read.** Correct and kept: the PIO
   reports what it served, so a read that returned `&EE` is knowable and must
   not count as a step. Necessary, not sufficient.
4. **LS3's sentinel loop** -- poll, keep the previous value, stop at 255.
   This is the right shape and it is what LS3 does, but LS3 advances a getter
   on a *timer* where this card advances it on each *read*. Values came back
   right, wrong, or with no sentinel at all, depending on timing. It also
   exposed two faults in the demo itself: `WAIT &FBEE,32` is a bitmask test,
   so 255 and 238 both satisfy it and it waits for nothing; and a retry cap of
   3000 is four seconds of BASIC, which looks like a hang.
5. **Replicate a handshake value across the FIFO**, on the reasoning that a
   value which cannot change until it is read cannot be served stale. It
   removes the starvation and introduces staleness: the leftover copies are
   read by the *next* getter, so values stop advancing.

The principle from 5 is still right -- replicate what cannot change, never
replicate what can -- but it needs the leftovers dropped at the moment the
handshake completes, and the protocol layer cannot reach the FIFOs to do it.

### 6. Queue the whole reply, because it is already known

All five attempts were trying to make a per-read sequence keep up with the
CPC. It never needed to be a per-read sequence.

A getter's entire reply exists the moment the getter is called: `0`, the
value, `255`, `0`. Nothing in it depends on when the CPC reads, or on how
fast. So it is handed to the download stream -- the same `dl_src`/`dl_off`
path the allophone reply (`|PHON`) uses -- which queues bytes ahead of the reader
in a FIFO four deep, fed by DMA. A read cannot starve while there is anything
left to serve, so there is nothing for the main loop to keep up with and the
`&EE` can no longer happen.

`&C7` keeps the stepped mechanism, because one read answered with one value
has no sequence to lose, and its FIFO is filled with copies of a value that
cannot change until it is read -- attempt 5's principle, applied where it
actually holds.

What this does *not* need is another state machine. The weakness `docs/board.md` records is
real and still there -- the responder pre-loads a byte rather than fetching
it during the bus cycle -- but it only bites when the byte to serve is not
yet known. For a getter it always is.

Two days of symptoms collapse into one sentence: 238 is `&EE` is the sampled
address is a starved read. "time: 32 : 238 : 238", "date is 20 238 - 238 -
238", a value right one run and wrong the next, and sometimes no sentinel at
all because the `255` was the byte that got eaten -- all one cause.

### Three rounds of "still wrong" that were not the card

Worth recording, because the time went here and not into the bug.

The card was right after the first flash. What the CPC kept running was the
old `RTC.BAS`, and the trace said so in the first dump: `Wff W14 Wff Wee
**Wc7**`. `&C7` is the handshake mode the old program selects, and its
staleness -- attempt 5 above, leftover FIFO copies read by the next getter --
produces a rotation by exactly one position. Mike read it off the screen
before the trace did: "weekday is counting seconds", and a first field
holding 21 when the clock said 18:13 and the room was 21 degrees. The
temperature is the last getter of the previous pass.

It took three attempts to deliver the new program. The disc image was
rebuilt, but the stick was never updated; then the stick was updated under
the name the build uses, `lambdaspeak-ai.dsk`, while the Gotek boots
`LSAI_DSK`; and a Gotek keeps serving the file it already opened unless the
image is re-selected.

Two lessons, and the second cost more than the first. **`Wc7` in the trace
answers "which program is running", and it was in the first dump taken** --
read for the writes only, so the one byte that mattered went past. And a
firmware fix was written and flashed for a one-behind pipeline in the card
on the strength of the rotation alone; it is in the tree because the
reasoning holds on its own, but it fixed nothing anyone had reported.

One caveat, and it is why this is worth re-testing rather than assuming:
getters now travel the same path as the allophone reply, so they inherit its bugs.
That path had one, found the same morning -- the starvation gate could not
tell a DMA-served byte from a genuine underrun, and ended streams one read
early. Fixed; see `docs/board.md`. Had the getters been moved here a day
earlier, they would have failed in a new way and the five attempts would have
become six. (Since re-tested: `RTC.BAS` reads the clock back on the card, and
passed the 2026-11-04 regression pass.)

### Found on the way, and worth having regardless

**`&DA` took its arguments in the reverse order.** It wants year, month, date,
weekday. LambdaSpeak 3's README says that in its prose and the exact opposite
in its command table; LS3's own `RTC.BAS` settles it. This card had the
table's order, so LambdaSpeak 3's clock program -- and anything else written
for it -- would have set the date completely wrong. Fixed. `&DB` was already
right: hours, minutes, seconds.
