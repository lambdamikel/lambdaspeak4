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
before noticing that `&FF 30 6` is all it takes.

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
| `&FF 8` / `9` | read at the cursor, with and without advancing |
| `&FF 10` | realtime monitor, receive |
| `&FF 11 lo hi` / `12` / `13` | move the read cursor |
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

This is the one genuinely new part. `&FF 50` at baud index 6 means realtime
MIDI, and at that rate incoming note-on messages play LambdaDrum samples
directly — the CPC does not have to be involved at all, and can be doing
something else or nothing.

There is no control byte for this, because none is free: of LambdaSpeak 3's
whole range only `&F6`, `&D0`, `&C4`, `&C1` and `&C0` were unassigned and all
five are now spent. None is needed either — asking for realtime pass-through
at MIDI baud says clearly enough what the port is for.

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
48 are used, and the one that is not is GP47, which cannot be driven. See
`docs/board.md`.

`J4` runs from +5 V, so the module's TX comes back through `R21`/`R22`
rather than straight into GP31, which is not 5 V tolerant. Its audio reaches
the card on `J8`, a 3.5 mm socket, and from there both the CPC's SOUND pin
and the line out. All of that is `docs/board.md`'s business, not the
firmware's.

MIDI in needs an optocoupler — a **6N137**, supplied from the card's +5 V
rail with its output pulled up to +3.3 V — and MIDI out two resistors. That
is the entire interface, with no breakout board, which is what was asked
for. See `docs/board.md` for why the two rails are deliberate.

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

## Driving MIDI the way the Ultimate MIDI Card does (`&EA`)

LambdaSpeak 3's serial mode can carry MIDI, but the software people already
have does not use it. TRACKER/CPC and the tablature composer drive the
**Ultimate MIDI Card**, Michael's own BluePillCPC design -- and that card sits
on the same two addresses this one does:

| | Ultimate MIDI Card | |
| --- | --- | --- |
| `&FBEE` write | a MIDI byte, straight out at 31250 baud | `ultimate-midi.c`, `WRITE PB6` |
| `&FBEE` read | the next buffered MIDI **IN** byte | `midi_in[read_cursor]` |
| `&FBFE` read | whether a byte is waiting | `byte_avail` |

So `&EA` makes this card answer the same way, and that software can drive it
with no second card in the machine.

**Pacing is the caller's job, and deliberately so.** A MIDI byte owns the wire
for 320 us at 31250 baud and no FIFO changes that. `midi.asm` waits 308 us
after every byte, with a comment recording why: TRACKER's first CPC version
sent them 98 us apart, 88% of bytes too fast, and the ones lost were program
changes -- so a channel that lost one stayed on Acoustic Grand Piano. Michael
heard piano on track 2 of BOOGIE on a real 6128. The card's only duty is not
to drop anything.

**There is no escape byte.** Every value from 0 to 255 is legal MIDI -- `&FF`
is System Reset -- so nothing can mean "leave the mode". The original needs a
reset too, so this one does as well.

### MIDI IN, and the per-port status it needed

The Ultimate card answers its two addresses differently: `&FBFE` says whether
a byte is waiting, `&FBEE` hands it over and drops it. This card could not do
that, because one status byte was computed and filled into **every** read
responder, so `&FBEE` and `&FBFE` always answered alike.

They no longer do. `ls4_proto_status_at()` takes the address and
`cpc_bus_poll()` computes one byte per port. Every mode but `&EA` returns the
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
stale copy in the 4.43 us before the loop comes round, and the CPC cannot get
back there that fast -- `IN A,(C)` alone is 3 us on a gate-array-stretched
464, and a poll-then-fetch pair is twice that.

And clearing a TX FIFO takes the RX FIFO with it, which used to be free:
`read_event()` was a no-op outside `read_pending()` by definition, so the most
a clear could cost was an activity blip. MIDI broke that -- a read of `&FBEE`
*is* what drops the byte, and it arrives outside `read_pending()`. A clear
that swallowed one would hand the CPC the same MIDI byte twice. So the clear
path now drains first and recomputes the status if the drain turned anything
up.

## Carrying MIDI the LambdaSpeak 3 way (`&F1`, baud index 6)

Both paths work, and they are not the same path. `&EA` is for software written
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
