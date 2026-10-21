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

### MIDI IN is not offered yet, and why

The Ultimate card answers its two addresses differently: `&FBFE` says whether
a byte is waiting, `&FBEE` hands it over. This card cannot do that yet. One
status byte is computed and filled into **every** read responder, so `&FBEE`
and `&FBFE` always answer alike -- see the refill in `cpc_bus_poll()`.

Supporting it means a status per port, which is a change to the code that the
SSA-1 handshake depends on, so it is not something to do blind. Until then
`&EA` reports "nothing waiting", which is at least true rather than
misleading.

MIDI **out** is the half the existing software needs: the tablature composer
declares `MSTAT equ #FBFE` and never reads it.
