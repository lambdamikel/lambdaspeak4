# A read-triggered handshake

**Status: implemented.** Both halves. Written in response to TFM's
suggestion on the CPC Discord; this document now describes what the firmware
does, and `sp0256/host/proto_test` checks it.

## What was suggested

> as soon as the CPC reads a value from the LS, then the LS knows that and
> provides the next value. In addition maybe the LS can be a bit quicker
> here and there, so the CPC does not need to wait. All that would make the
> fastgetters and slowgetters obsolete, the software on CPC could be made
> more reliable and smaller.

In other words: let the **read cycle itself** be the trigger, instead of the
CPC and the card each counting time and hoping they agree.

## Why LambdaSpeak 3 could not do this

Not for want of trying. On LambdaSpeak 3 the CPLD holds a byte for the CPC
to fetch, but the ATmega has no timely way to learn that the fetch happened:
the CPLD would have to raise a flag, and the AVR would have to notice it,
and by then the Z80 has moved on. So the only workable contract was a
*timed* one -- hold each byte long enough that the CPC cannot miss it -- and
that is where fast, medium and slow getters came from. They are not a
feature; they are a workaround for not being able to see the read.

## Why LambdaSpeak 4 can

The PIO read responder does not merely *serve* a read. It **is** the read.
It waits on /RD and /IORQ, matches the address, and drives the byte, all
inside the cycle. The trigger TFM is describing already exists in hardware.

Better: the mechanism is already in the program and is currently being
suppressed. Here is the relevant line:

```
    pull noblock            ; status byte
    out pins, 8             ; put it on the bus
```

**`pull` consumes one word from the TX FIFO per read.** The card is already
read-driven at the hardware level. What hides it is the refill loop:

```c
/* Keep every read responder's FIFO topped up with the current status */
while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status);
```

Flooding the FIFO with the same byte makes every read return the same value.
Feed it a *queue* instead and each read returns the next thing. That is the
whole change, in one sentence.

The state machine can also say so explicitly. Its RX FIFO is unused, and the
tail of the program has slack because the bus cycle is over:

```
    set pins, 0             ; '245 listens again
    push noblock            ; <- a read completed; costs nothing here
```

## Two separable changes

They have very different compatibility stories and should be decided
separately.

### (i) Advance the existing sequence on reads, not on a timer

The getter sequence today is `0` (busy), the value, `255` (sync), `0`, then
the mode's ready byte. Drive that from reads rather than from a delay and
**the byte sequence is identical**. Existing software sees exactly what it
saw before, and cannot miss a step or see one twice, because there is no
longer a race to lose.

The delay commands `&E4`, `&E0` and `&E5` become no-ops -- obsolete exactly
as TFM predicts, without anything having to stop sending them.

**The one real incompatibility:** a read that is *not* part of a getter now
advances the sequence. Under the timed scheme, stray reads were harmless.
Software that polls READY in the middle of a getter would go wrong. In
practice a getter is a tight poll loop and every read belongs to it, but it
is a behaviour change and should be called one.

### (ii) A short protocol: one read, one value

The `0`, value, `255`, `0` dance only exists to let software find the value
without knowing when it arrived. Once reads are the trigger, that is solved,
and a getter can be: send the command, read once, get the value. No
sentinel, no previous-value bookkeeping, no loop.

This is the "smaller and more reliable" part, and it is **not** backward
compatible: old software waits for a `255` that never comes.

## The awkward part: there is no control byte left

LambdaSpeak 3 left five unassigned -- `&F6`, `&D0`, `&C4`, `&C1`, `&C0` --
and LambdaSpeak 4 has spent all five on the expansion ROM, LambdaDrum and
FS's echo-byte mode. So (ii) needs a decision rather than an opcode:

1. **Reclaim a low-value byte.** `&CF` is "Get Mode, LambdaSpeak 1.95
   compatibility" and is the weakest thing in the table.
2. **Reinterpret `&E5`.** It already means "I want the fastest getters";
   under LambdaSpeak 4 it could mean "use the handshake", which is what
   asking for speed now amounts to. No new byte, and arguably what the
   sender meant.
3. **A two-byte escape**, as serial mode already uses -- but the natural
   prefix, `&FF`, is reset everywhere else.
4. **Make (i) unconditional and leave (ii) for a ROM that opts in another
   way**, since `&C9` already reports firmware version 40 and lets software
   detect LambdaSpeak 4.

### Which byte, concretely

LambdaSpeak 3's `&C2`-`&C8` group is the place to look, and there is a
useful fact: **LambdaSpeak 4 implements none of them yet.** So this is not
retiring a feature, it is deciding which ones to write.

| | | keep? |
|---|---|---|
| `&C5` | Run port echo test | **Yes, and early.** This is the bring-up tool for `cpc_bus.pio`, which is the least proven thing on the board. More valuable here than it was on LambdaSpeak 3 |
| `&C3` | Speak current mode | **Yes.** LambdaSpeak 3's own manual points at it — the card boots silently, and this is how you ask what it is doing |
| `&C8` | Speak copyright/info | Yes. It is how the card says what it is |
| `&C6` | Sing *Daisy* | Yes. It costs one string, and this card has a real DECtalk to sing it with |
| `&C7` | HAL 9000 quote | **No — dropped.** Not wanted on this card |
| `&C2` | Run PCM test program | No, but keep in reserve |

**`&C7` is the byte to spend on the handshake.** It is the only one being
dropped as a feature rather than merely judged weak, so nothing is lost at
all.

`&C2` is the next weakest and is not being written either: its job — prove
PCM works — is done better by uploading a kit and playing it, and
LambdaSpeak 3's own table notes it needs a reset to escape, which is
hostile. Leaving it unassigned gives the table **one spare byte**, which it
has not had since the expansion ROM, LambdaDrum and echo-byte took the last
five.

The residual risk is the same whichever byte is chosen: software sending it
expecting the old behaviour gets a silent mode change instead. For `&C7`
that means an easter egg somebody types once, which is about as small as
this risk gets.

Option 2 stays attractive for change (i) alone, because software asking for
the fastest getters is asking for exactly what the handshake provides. It
cannot carry (ii), though: old software sending `&E5` would break.

This is TFM's call as much as anyone's, since his ROM is the software that
would use it.

## Bulk reads, which this also unlocks

With reads as the trigger, `INIR` becomes usable and a download stops being
a byte-at-a-time conversation.

The timing works out, but only just, and not the obvious way:

| | |
|---|---|
| `IN A,(n)` at 4 MHz | 2.75 µs between reads — 412 RP2350 cycles to refill |
| `INIR` at 4 MHz | 5.25 µs per byte — 788 cycles |

Plenty, *except* that `audio_mix_fill()` runs as a burst: 256 samples at
roughly 50 cycles each is about **85 µs**, which is sixteen `INIR` reads.
A four-deep FIFO underruns long before that finishes, and an underrun puts
the port address's low byte on the bus instead of data.

So bulk reads must be fed by **DMA from a RAM buffer into the TX FIFO**, not
by the CPU — the same shape as the ROM responder. Single-byte getters are
fine from the CPU; `&F7` sample downloads are not, and would want this
anyway.

## As built

**Change (i) is unconditional.** The five-step sequence is identical, but
each step is advanced by a completed read rather than by a delay. The PIO
read responder pushes a word when the CPC has taken a byte; `cpc_bus_poll()`
drains those and calls `ls4_proto_read_event()`.

`&E4`, `&E0` and `&E5` remain legal and now change nothing about timing --
obsolete exactly as predicted.

**Change (ii) is `&C7`.** One command, one read, one value: no busy byte, no
255, no previous-value bookkeeping.

**Leaving handshake mode costs no byte.** `&E4`, `&E0` and `&E5` ask for
timed getters, which is the same as asking for the old five-step protocol,
so they also clear it. The delay value they carry is ignored; the intent
behind them is not.

**Two implementation details that matter:**

*Only one byte is queued while a sequence is in flight.* The TX FIFO is four
deep and is normally kept full, because the ready byte is the same every
time. During a getter that would hand the CPC up to four stale copies of a
value that has already moved on, so the refill switches to one at a time.

*The audio mixer now fills in 32-sample chunks.* A whole 256-sample buffer
is about 85 us of work, during which the main loop cannot service the bus --
long enough for a Z80 poll loop to read several times and find nothing
queued. A chunk is about 11 us, inside one `IN` instruction. This bounds the
main loop's worst case for everything, not just getters.

## What it buys

* Fast and slow getters become obsolete, as suggested.
* The CPC side loses its timing loops and its previous-value bookkeeping.
* A getter stops being able to fail intermittently, because the failure mode
  it has today is a race, and there is no longer a race.
* Downloads can use block I/O.

## What it costs

* Stray reads during a getter change meaning.
* (ii) breaks old software outright, hence the mode.
* One control byte, from a table that has none spare.
