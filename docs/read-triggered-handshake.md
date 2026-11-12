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

Better: the mechanism was already in the program, and was being suppressed.
Here is the relevant line:

```
    pull noblock            ; status byte (see the underrun note above)
```

**`pull` consumes one word from the TX FIFO per read.** The card was already
read-driven at the hardware level. What hid it was the refill loop:

```c
/* Keep every read responder's FIFO topped up with the current status */
while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status);
```

Flooding the FIFO with the same byte makes every read return the same value.
Feed it a *queue* instead and each read returns the next thing. That is the
whole change, in one sentence -- and it is what `cpc_bus.c` does: a getter's
reply or a download goes into `&FBEE`'s FIFO through a DMA channel paced by
the state machine itself, and the plain status is all the loop still tops up.

The state machine also says so explicitly. Its RX FIFO had no other use, and
the tail of the program has slack because the bus cycle is over:

```
    set pins, 1             ; '245 listens again
    push noblock            ; a read of our port completed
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

The delay commands `&E4`, `&E0` and `&E5` no longer set a delay -- obsolete
exactly as TFM predicts, without anything having to stop sending them. What
they still do is ask for the old five-step getters, so they are also the way
back out of `&C7`'s handshake (below).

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

(Settled: (ii) took `&C7` -- *Which byte, concretely*, below. And since
2026-11-05 what this card adds goes behind `&D0` as `&D0 &40`-`&45`, with
room after them, so a new command no longer needs a byte of its own. The
options are kept as the reasoning.)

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
   way**, since `&C9` already reports firmware version 100 and lets software
   detect LambdaSpeak 4.

### Which byte, concretely

LambdaSpeak 3's `&C2`-`&C8` group was the place to look, and when this was
written there was a useful fact: LambdaSpeak 4 implemented none of them. So
this was not retiring a feature, it was deciding which ones to write. What
each became, in `ls4_proto.c`:

| | LambdaSpeak 3 | LambdaSpeak 4 |
|---|---|---|
| `&C2` | Run PCM test program | **The card's own chime**, through the PCM path with no DECtalk in it and nothing in the sample store. It returns at once -- no reset to escape |
| `&C3` | Speak current mode | The same, in LambdaSpeak 3's words. It was PlayCity's switch until 2026-11-05 |
| `&C5` | Run port echo test | Accepted, not implemented. It was the bus LEDs until 2026-11-05 |
| `&C6` | Sing *Daisy* | Accepted, not implemented. It was PlayCity's state until 2026-11-05 |
| `&C7` | HAL 9000 quote | **The handshake.** The quote is not wanted on this card |
| `&C8` | Speak copyright/info | Not implemented: the byte is ignored |

**`&C7` is the byte spent on the handshake.** It was the only one dropped
as a feature rather than merely judged weak, so nothing was lost at all.

`&C2` was judged the next weakest and left unassigned at first: its job —
prove PCM works — is done better by uploading a kit and playing it, and
LambdaSpeak 3's own table notes it needs a reset to escape, which is
hostile. It was written after all, because LS3.ROM's `|PCMTEST` sends it
and was getting nothing; the chime does the job without the hostility.
`&C3`, `&C5` and `&C6` went to PlayCity and the activity LEDs at first, and
came back on 2026-11-05: `&C3` took a parameter here but not in LambdaSpeak 3,
so its programs lost the byte after it. PlayCity and the LEDs are `&D0`
sub-commands now ([`ls3-rom-commands.md`](ls3-rom-commands.md)).

The residual risk is the same whichever byte is chosen: software sending it
expecting the old behaviour gets a silent mode change instead. For `&C7`
that means an easter egg somebody types once, which is about as small as
this risk gets.

Option 2 stays attractive for change (i) alone, because software asking for
the fastest getters is asking for exactly what the handshake provides. It
cannot carry (ii), though: old software sending `&E5` would break.

This was TFM's call as much as anyone's, since his ROM is the software that
would use it. (It went to `&C7`.)

## Bulk reads: not with INIR

An earlier draft of this said the handshake unlocks `INIR`. **It does not,
and that is the CPC's fault rather than this card's.**

The Amstrad engineers select devices with the **high** address byte -- bits
A15-A8, which come from `B` in `IN r,(C)`. Every other common Z80 machine
decodes the low byte, where it does not matter that the block instructions
use `B` as their counter. On a CPC it matters completely: `INIR` decrements
`B` after each byte, so the port address changes on every iteration. Start
at `&FBEE` and the next read is at `&FAEE`, then `&F9EE`, and so on down.

`IN A,(n)` is no better for a run, for a different reason: it puts `A` on
A15-A8 *and* receives the byte there, so the second read addresses whatever
the first one returned.

What does work is an ordinary loop with the counter somewhere else:

```
    ld   bc,&FBEE
    ld   hl,buffer
    ld   e,length
loop:
    in   a,(c)          ; B stays &FB, so the port stays put
    ld   (hl),a
    inc  hl
    dec  e
    jr   nz,loop
```

41 T-states, about **10.25 µs** a byte at 4 MHz. Half the speed `INIR` would
have given, and entirely usable -- a 512-byte page in about 5 ms.

That number also sets a constraint on this card: the firmware has roughly
1500 RP2350 cycles to queue the next byte between reads, and nothing in the
main loop may take longer than about 10 µs. It is why the audio mixer fills
in 16-sample chunks (~5 µs) rather than whole 256-sample buffers (~85 µs).

## What it buys

* Fast and slow getters become obsolete, as suggested.
* The CPC side loses its timing loops and its previous-value bookkeeping.
* A getter stops being able to fail intermittently, because the failure mode
  it has today is a race, and there is no longer a race.
* Downloads can be read in a plain tight loop, with no timing (not with
  `INIR` -- see above).

## What it costs

* Stray reads during a getter change meaning.
* (ii) breaks old software outright, hence the mode.
* One control byte, from a table that has none spare.

## |SPO and |PHON: letter-to-sound, from the card

`&D0 &40 0` speaks a line of English through the SP0256 (through DECtalk in
the SSA-1 and DK'tronics emulations); `&D0 &41 0` hands
the allophones back instead. Both take the text a byte at a time and act on a
carriage return. (They were `&E8` and `&E9` until 2026-11-05 -- LambdaSpeak 3's
"confirmations off" and "on", which its programs send.)

The rules are NRL Report 7948 -- Elovitz, Johnson, McHugh and Shore, 1976, a
US Government work -- reimplemented in `sp0256/src/nrl.c` from the report's
own notation. That file already existed and was already shared verbatim with
the Perfect Paul ][ Apple II card; it was simply never built into the firmware
or reachable from the CPC. It is both now.

**Why this is worth a command.** Amstrad's 1985 expression of the same
rules, the SSA-1 driver's `|SAY`, is a relocatable Z80 blob that is not
redistributable, so every CPC program wanting letter-to-sound has had to
extract it from a driver the user owns -- `extract_nrl.sh` in the vector head
repository exists for exactly that, and costs 6 KB in any program that carries
the result. A card that already holds a clean implementation can just be asked.

**`&D0 &41` is where the read-triggered handshake earns its keep.** The reply is a
sync byte, a count, and then that many allophones, and nothing times anything: each read
of `&FBEE` advances the card by one byte through `ls4_proto_read_event()`,
which is the same machinery an EEPROM download uses. The source of that stream
used to be the drum store and nothing else; it is a pointer now, so the
allophones travel the same path.

The sync byte is what removes the last piece of timing. The rules run in the
main loop, but the Z80's next `IN` is three to six microseconds after its `OUT`
of the carriage return, so a caller reading immediately gets a status byte. It
polls for `&AA` instead, which no status can be: the SP0256 modes answer `3F`,
`7F`, `BF` or `FF`, and the emulation modes `BF`, `7F` or `3F` -- the same
floating low bits. Reads before the reply is ready return the status and
advance nothing, so polling is free.

LambdaSpeak 3 used bit 5 as a ready flag -- `WAIT &FBEE,32` -- which cannot
work here, because `SP0_FLOAT` sets bit 5 in every SP0256 status byte. And a
getter on LambdaSpeak 3 needed delays anyway, because its CPLD held a byte the
ATmega could not learn had been taken.

```basic
10 OUT &FBEE,&D0:OUT &FBEE,&41:OUT &FBEE,0
20 a$="HELLO MICHAEL":FOR i=1 TO LEN(a$):OUT &FBEE,ASC(MID$(a$,i,1)):NEXT
30 OUT &FBEE,13
40 IF INP(&FBEE)<>&AA THEN 40 : REM poll for the sync
50 n=INP(&FBEE)
60 FOR i=1 TO n:PRINT INP(&FBEE);:NEXT
```

Verified on the host by `sp0256/host/sayspo_test.c`, which drives the protocol
exactly as a CPC would and prints the allophones that come back, for one
phrase given on its command line. It does not compare them itself: run
`say_rules` on the same text -- the same rules reached directly rather than
through the protocol -- and compare. Seven phrases agreed when this was
written.

**One placement trap, and it cost a round.** The text collector has to sit with
the other states that swallow every byte -- `ECHO`, `LED`, the upload stages --
*above* the control-byte switch and the mode dispatch. Put below them it never
sees a character: in an SP0256 mode every byte under 128 is an allophone, so
"HELLO" was spoken as five allophones and the rules were handed an empty line.
The symptom was a reply of 127 bytes all reading `BB2`, which is `&7F` and
`&3F` -- the status byte, because no download had been set up at all.
