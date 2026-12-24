# PlayCity — six more AY channels, in firmware

Researched 2026-10-02, and since implemented and verified on a real 464 —
see [On the card](#on-the-card). The research is from CPCWiki's PlayCity page
and from Arkos Tracker 2's own replayer source, not from memory.

**The conclusion first: this costs no hardware, no PIO and no board space,
and the board can do it**. The only thing LambdaSpeak 4 cannot do is PlayCity's
*detection*, and the music path does not use it.

## What PlayCity is

A CPC expansion by **TotO**, previously the CTC-AY, released **April 2014**
in MX4 format — the same connector this card uses. Two AY-compatible
**YMZ294** chips give **6 channels, stereo**, with a mono mix into the CPC
speaker.

It is not only a sound card. It also carries a Z80 CTC with four
counter/timer channels, IM2 vectorised interrupts, raster interrupts via the
CRTC CURSOR signal, and a light pen/gun connector. **Those are the parts
LambdaSpeak 4 cannot do**, and they do not matter for music — see below.

`Play2CPC` by **Abalore and TotO** is the successor, built around an OPN3
(YMF288): 3 SSG channels, 6 four-operator FM channels and 6 digidrums. It
"follows the PlayCity specification" on ports but is only partially
compatible, because software asking for 6 SSG channels gets 3. **PlayCity is
therefore the common subset and the right target**; its FM would be a later
firmware-only extension on ports that already exist.

## The ports

All writes. The YMZ registers are **write-only**.

| port | |
|---|---|
| `&F8FF` | soft reset — resets both PSGs and returns the clock to 2 MHz |
| `&F880` | CTC channel 0: write `$7F`, then a frequency index |
| `&F984` | right PSG — select register |
| `&F884` | right PSG — write value |
| `&F988` | left PSG — select register |
| `&F888` | left PSG — write value |
| `&F881` | CTC channel 1 — **raster/NMI, not needed for sound** |
| `&F882`, `&F883` | CTC channels 2/3 — general purpose, IM2 interrupts |

Note how select and write relate: **same LSB, MSB one apart**. Arkos exploits
it directly, which is worth knowing when writing the decode:

```asm
ld bc,#F988      ; or #F984 for the right PSG
out (c),h        ; select register
dec b            ; -> #F888 / #F884
out (c),l        ; write value
```

The registers are the AY's, except there are no I/O registers (`$0E`/`$0F`).
No initialisation sequence is required.

### The clock, which is the one subtle part

By default the YMZs run at **2 MHz internally — they sound like an Atari
ST**, not a CPC. Software that wants CPC pitch reprograms CTC channel 0:

```asm
ld bc,#F880
ld hl,#7F01
out (c),h        ; $7F = clock generator
out (c),l        ; $01 = 1.00 MHz = CPC AY
```

So the firmware must track that index or **every tune plays in the wrong
key**. This table is decoded from Arkos Tracker's own
`PSGFrequenciesToYMZFlag` data, so it is exact rather than the rounded MHz
figures on the wiki:

| index | PSG clock, Hz | |
|---|---|---|
| `$1` | 1 000 000 | **CPC** |
| `$2` | 1 500 000 | |
| `$3` | 1 670 000 | |
| `$4` | 1 750 000 | **ZX** |
| `$5` | 1 800 000 | **~MSX** |
| `$6` | 1 830 000 | |
| `$7` | 1 860 000 | |
| `$8` | 1 880 000 | |
| `$9` | 1 890 000 | |
| `$A` | 1 900 000 | |
| `$B` | 1 910 000 | |
| `$C`, `$D` | 1 920 000 | |
| `$E`, `$F` | 1 930 000 | |
| `$0` | 1 990 000 | **~ST** |
| unset / after reset | 2 000 000 | **ST** |

Arkos sets the clock by *looking up the song's own PSG frequency* in that
table. If the song's frequency is not in it, the player writes nothing and
the hardware stays at 2 MHz — "which is good, as it is the only way to select
it", says the source.

## Why this costs nothing on the board

**No port conflict.** LambdaSpeak 4 answers on `&FBEE`, `&FAEE` and `&FBFE`,
and as the disc controller on `&FB7E`/`&FB7F` (`sp0256/src/cpc_bus.c`).
PlayCity is `&F880`–`&F8FF` plus `&F984`/`&F988`. Disjoint.

**No PIO.** The per-port read responders exist because *reads* must answer
within a microsecond. Every PlayCity sound port is a **write**, and the write
watcher already samples every write on the bus — one state machine, 32 bits
from `D0` up, so each FIFO word carries the data and the full 16-bit address
for every port on the machine. Recognising six more addresses is CPU-side
work. `pio0` is full; `pio2` has two spare beside the write watcher and the
fast ROM select (`rom_select`), and `pio1` all four. None are needed.

**No hardware.** All sixteen address lines are already buffered in, and the
card has no decode glue by design.

**No mixer work.** The audio already lands in `audio_mix`, through the filter
and out to both `J9` and the CPC's SOUND pin.

So the work is: decode six addresses out of the write FIFO, keep two AY
register files, render six channels, and apply the clock table.

## What LambdaSpeak 4 cannot do

PlayCity's CTC half needs CPC connector pins this card does not wire:

```
   pin 35  /INT      IM2 vectorised interrupts, CTC channels 2/3
   pin 36  /NMI      CTC channel 1 output -- raster interrupts
   pin 46  CURSOR    CTC channel 1 input -- the CRTC cursor signal
   pin 47  LPEN      light pen/gun
   pin 50  CLK4      4 MHz system clock
```

`CURSOR` is what makes PlayCity's raster interrupts jitter-free: the CRTC
emits a pulse at a programmable screen position and the CTC counts scanlines
from it. `LPEN` is literally a light gun socket. **Neither has anything to do
with sound.**

### The detection problem, and why it does not bite

PlayCity has no detection port. Both published routines work by programming
**CTC channel 1** and seeing whether an **NMI** arrives — SyX's, from 2013,
and a tighter cycle-counted macro that writes `inc a` / `retn` into `$0066`
and checks whether `A` was incremented "every 8 NOPs". A card that accepts
the writes and does nothing reads as absent.

**But the Arkos replayer does not detect.** Audited directly:
`players/serial/z80/sources/PsgCpc_PlayCity.asm` contains no reference to
`$0066`, `retn`, NMI, or `&F881`. It writes the reset, writes the clock,
and writes registers. The 9-channel tester is the same; its `di`/`ei` are
ordinary interrupt masking around the player call and its `#7F03`/`#7F10`
are gate-array border and ink writes.

So **an Arkos-produced PlayCity tune plays on this hardware with no `/NMI`
at all.**

What remains unknown is per-program, not per-player. Because the Arkos driver
deliberately does no detection, any program wanting to support both a plain
CPC and a PlayCity must write that check itself. Expect:

* a demo or game released **for** PlayCity — assumes it, **works**;
* a game with a "6 channels: on/off" menu — user decides, **works**;
* a program that auto-configures — gets no NMI, **falls back to 3 channels**.

The failure mode is benign: it degrades to the CPC's own AY, it does not
crash or go silent. SymbOS is the one most likely to detect, being an OS that
enumerates hardware.

### If detection turns out to matter

It needs `/NMI`, which needs a GPIO and a transistor.

**The GPIO is the hard part, and `GP47` is not the answer.** It is tempting,
but on the PSRAM variants of the Core2350B it is the PSRAM's chip select,
owned by the QMI and holding the drive's disc. (This said it was tied to
`BOOTSEL` through a 0 Ω `R11`; measured on a spare module on 2026-11-12, the
two pads are not linked -- see `docs/board.md`, *Choosing the module*.)

Nor can an address line be borrowed. `A0`–`A15` arrive as the **outputs** of
`U2`/`U3`, 74LVC245s with `DIR` tied for A→B, so making one of those GPIOs an
output would drive straight into a buffer output. Freeing one means lifting a
'245 channel too — and the decode needs them: `A0` indexes the emulated ROM,
`A15` makes the `/ROMEN` decision, and masking `A14` would make the card
answer at CRTC addresses, since `&BBEE` and `&FBEE` differ only in that bit.

What is actually available is **a pin currently spent on light**:

* one segment of the LED bar (`GP35`–`GP44`) — nine segments instead of ten,
  and the mode/meter split would need rethinking;
* or `GP45`, the `READ`/`WRITE` activity LEDs.

Both are plain GPIO already configured as outputs with nothing in the way,
which makes them a far cleaner swap than anything involving the module.

**The driver:** `/NMI` is a wired-OR line and the CPC holds it at **5 V**.
RP2350 GPIOs are not 5 V tolerant, so the dangerous state is *releasing* the
line, not driving it. It needs open drain:

```
   GP45 --[1k]--| NPN base (2N3904/BC547) or N-FET gate (2N7002)
                     collector/drain ---- J1 pin 36  (/NMI)
                     emitter/source  ---- GND
```

High asserts, low releases, and 5 V never reaches the module. The inversion
is free in firmware. A spare `74LVC245` channel will **not** do: '245 outputs
are push-pull, which is wrong for a wired-OR line and would fight any other
NMI source.

Note the second detection routine is **cycle-counted** — the NMI must land
during a specific `out`, not merely eventually. Comfortable at 150 MHz, but
it is a real-time constraint rather than a flag to set at leisure.

**Decided by evidence so far:** the sound is built, and everything run on it
(ReSeT #10, the Arkos player, the demos) plays without detection. If
something ever refuses, the bodge is a transistor on `GP45` or an LED-bar
pin, plus CTC channel 1 emulation.

## The chip, written and in tune

`sp0256/src/psg.c` is the PSG itself — three tone channels, noise and
envelope, with the clock as a parameter rather than a constant because
PlayCity's is not fixed. `sp0256/host/psg_test` checks it the only way worth
checking a sound chip: by **rendering and measuring**, against the CPC's own
published note table rather than against my own arithmetic.

    middle C, period 239 at 1 MHz                  261.00 Hz   want 261.58
    A 440, period 142 at 1 MHz                     440.00 Hz   want 440.14
    C an octave up, period 119                     525.00 Hz   want 525.21
    the same period at the 2 MHz power-up clock    523.00 Hz   want 523.17
    clock index 1 is the CPC                       261.00 Hz   want 261.58

The fourth line is the whole reason the clock is a parameter: the same period
is an **octave high** at the 2 MHz a PlayCity powers up with. That is the
Atari ST sound this document warns about, reproduced on purpose.

**Two things the measuring caught.**

A tick accumulator that clamped to a minimum of one tick per sample ran the
chip at the *sample* rate whenever its own divided rate was lower — which is
any 1 MHz part rendered above 125 kHz. It measured perfectly at 2 MHz and a
fifth sharp at 1 MHz, and no amount of reading the code would have shown that
as quickly as rendering a note and counting the edges.

And a test that was wrong about the hardware. It asserted that disabling both
tone and noise in register 7 silences a channel. It does not: the mixer is
`(tone OR toneOff) AND (noise OR noiseOff)`, so turning both off leaves a
constant 1 and the channel holds its amplitude as **DC**. That is how AY
sample playback works, and the chip was right while the test was not. It now
checks the tone stops *moving*, which is the thing that was actually meant.

## The decode, and where it joins the card

`sp0256/src/playcity.c` is the board: two PSGs, the one CTC channel that
matters, and the port map above. It joins the firmware in **two lines** —

* `cpc_bus_poll()` offers it every I/O write. It returns 0 for an address
  that is not its own, so nothing else is disturbed.
* `audio_mix_fill()` adds `playcity_mix()` to the sum, which is zero and
  cheap until something has actually written a register.

That is the whole integration, and it is small because **every PlayCity port
is a write**. No read responder, no PIO state machine, no contention for the
data bus — the exact opposite of the disc controller, which has no state
machine of its own and borrows two of `pio0`'s speech read responders while
the CPC is using the drive.

`sp0256/host/playcity_test` drives it through the ports rather than calling
the chip, including the `dec b` that makes select and write one apart:

    left PSG at the 2 MHz power-up clock (an octave high)   524 Hz
    after the CTC clock sequence, middle C                  262 Hz
    a bare $01 does not change the clock                    524 Hz
    right PSG plays too, and independently                  440 Hz
    &F8FF resets both PSGs to silence                       0 loud
    &FBEE / &FF00 / &F881 are not PlayCity's                refused
    the boot peripheral reset alone does not look like use  still inactive

Several of those guard against mistakes rather than check features. A bare
`$01` to `&F880` must **not** be taken as a clock constant — `&F880` is a Z80
CTC register, and the CTC's rule is that only a *control word* (bit 0 set)
which also sets bit 2 says a time constant follows. Bit 0 clear is an
interrupt vector. Get that wrong and ordinary CTC traffic retunes the card
mid-tune. `&FBEE` and `&FFxx` must be **refused**, or this
decode swallows the card's own port or Amdrum. And `&F8FF` is the CPC's
*generic peripheral reset*, which AMSDOS writes once at boot, and the 464's
firmware again whenever `RUN"` starts a machine-code program — so it resets
the PSGs but must not make the card look *used*, or every machine would
render six silent channels forever.
It also clears a half-sent command, an upload or an unfinished `|SPO`/`|PHON`
line -- but not MIDI, echo or serial mode (it did from 2026-11-04 to
2026-11-05, until that broke `|MIDI`, `RUN"TRACKER`), and deliberately not
a speech or drum mode, because PlayCity software writes `&F8FF` mid-tune
too, and a DECtalk-and-PlayCity program like `PCDTALK.BAS` would lose its
voice. `rom/README.md` has the list.

## Cross-checked against MAME's own PlayCity

MAME emulates a real PlayCity (`-exp playcity`), so the emulation can be
compared against an independent one instead of only against arithmetic. The
Arkos sequence was written straight to the ports from Lua — soft reset, clock
generator, registers — and MAME's audio recorded with `-wavwrite`, then
measured by counting zero crossings.

| | MAME's PlayCity | `psg.c` |
|---|---|---|
| clock constant 1, period 239 | **261.3 Hz** | **262.0 Hz** |
| clock left unprogrammed, period 239 | **1046.1 Hz** | 524.0 Hz |

**The first line is the result**: two independent implementations, the same
register writes, agreeing to 0.3% on the note a CPC would actually hear.

**The second is a discrepancy**, and the card author's own sources now explain
where it comes from. `supergrafx.i` documents the CTC channel this hangs on:

    CTC_TIM0  EQU $F880   ; Channel 0 (I: 4 MHz clock | O: YMZ clock)

The channel's **input is 4 MHz**, and its output is the YMZ clock. MAME's
un-programmed figure is exactly what that input reaching the chips undivided
would sound like; the 2 MHz used here comes from CPCWiki's description of the
power-up state. So MAME's number has a mechanism behind it and this one has a
document, which is not the same as knowing. It stays at 2 MHz until a real
board settles it, and the consequence is confined to one case: **software
always programs the clock before its first register write** — now not an
assumption but a measurement, because ReSeT #10 does precisely that (below).
The un-programmed pitch is only audible if you poke registers by hand first,
which is what `PLAYCITY.BAS` option 1 deliberately does.

## Verified against ReSeT #10, the PlayCity music disc

Everything above drives the emulation with sequences *we* wrote. ReSeT #10 is
the other thing: a PT3 TurboSound music disc by the card's own author, the
only real PlayCity software obtainable, inside `Playcity_examples.zip` on
CPCWiki. Played on `cpc6128 -exp playcity` under MAME with `emu/reset10.lua`
tapping the I/O space, it yields **78,686 port writes over 52 seconds** —
and that trace answers three questions no test of ours could.

**It found a bug.** ReSeT #10 programs the clock like this:

    LD   BC,CTC_TIM0
    LD   HL,CTC_START_COUNTER * 256 + 4
    OUT  (C),H          ; $77 -- control word, time constant follows
    OUT  (C),L          ; $04 -- the ZX clock

`$77`, where the Arkos example writes `$7F` — the same control word without
`CLK_TRIGGER`. The decode here matched the literal byte `$7F`, so it ignored
this, left the chips at the power-up clock and would have played the entire
disc an octave out while reporting nothing wrong. Matching the CTC's actual
rule — bit 0 for a control word, bit 2 for "constant follows" — fixes it, and
both sequences now arm. *A hand-written test cannot find this, because the
hand that writes the test is the hand that chose the byte.*

**Nothing but our six ports, and no reads at all.** Every one of the 78,686
writes is to an address this decode claims, and the read tap on `&F8xx`/`&F9xx`
caught **zero** accesses across the whole run:

    742  F988   left  select        690  F888   left  write
    742  F984   right select        690  F884   right write
      4  F8FF   peripheral reset      2  F880   CTC: $77 then $04

That is the design assumption of `playcity.h` — *everything here is a write* —
confirmed by real software rather than asserted. The selects outnumber the
writes by 52 because the player skips register 13 when the envelope shape has
not changed, selecting it and then not writing: a select with no write must be
harmless, and is.

**And it is the same tune.** `sp0256/host/pcreplay` feeds the captured stream
back through `playcity.c` at its original timings and renders a WAV, which
puts our rendering and MAME's side by side on the same 48 kHz timeline:

| | |
|---|---|
| writes decoded by `playcity.c` | **78,686 of 78,686** |
| clock constant latched | **4** — the ZX clock, as the source asks |
| best-fit pitch offset against MAME | **0 cents** |
| mean spectrum correlation, 60–4000 Hz | **0.972** |
| loudness envelope correlation, 20 ms frames | **0.863** |

Zero cents is the figure that matters: across 27 seconds of six-channel music
there is no octave, no semitone and no drift between this chip emulation and
MAME's YMZ294s fed through a real CTC — which also means the clock table's
constant 4 is right, independently of how it was decoded.

The residue is **amplitude, not pitch**: in about a fifth of the analysis
windows a different one of the six simultaneous notes comes out loudest.

**That residue was put down to the volume curve and the mono fold, and most of
it was our mistakes.** On 2026-12-23 Mike heard a constant noise behind this
tune, and `psg.c` turned out to have four things wrong:

| | effect |
|---|---|
| the envelope stepped every 32 × period ticks instead of every period | a drum's decay lasted 32 times too long, and a buzzing bass was a plain tone |
| envelope shapes 11 and 13 came to rest silent instead of loud | notes missing |
| the volumes were an AY-3-8910's, not a YMZ294's | quiet voices up to 6 dB too loud |
| a sample was the chip's average over it, which lets overtones fold back | false tones 19-31 dB under each note; now 44 dB or more |

Against a longer MAME recording, 62 seconds of music without the drive's
sounds, each chip compared with its own channel, before and after. The error is
of the tone balance, per third octave from 40 Hz to 9 kHz; the correlation is of
the loudness in 20 ms frames:

| seconds, chip | error before | after | loudness before | after |
|---|---:|---:|---:|---:|
| 23-30, left  | 2.6 dB | **0.4 dB** | 0.864 | **0.993** |
| 23-30, right | 0.4 dB | **0.3 dB** | 0.994 | **0.999** |
| 30-50, left  | 3.5 dB | **0.6 dB** | 0.758 | **0.981** |
| 30-50, right | 1.6 dB | **0.7 dB** | 0.889 | **0.950** |
| 50-84, left  | 2.1 dB | **0.3 dB** | 0.891 | **0.967** |
| 50-84, right | 2.1 dB | **0.3 dB** | 0.415 | **0.710** |

The table further up is from before the corrections. `psg_test` checks all
four now, and the old `psg.c` fails it. Some hiss is the tune's own: from
about 30 seconds into the recording a noise channel is on nearly all the time.

Reproduce with the trace in the tree:

    xz -dc emu/traces/reset10.txt.xz | sp0256/host/pcreplay - ours.wav 48000

and recapture it with `DSK=/path/to/ReSeT10.dsk tools/run_reset10.sh`, which
writes `emu/traces/reset10.txt` and MAME's own WAV beside it. That needs
MAME, the CPC system ROMs, and a checkout of `animated-speaking-cpc-vector-head`
next to this one (the script sources its `src/tools.sh`; `VH=` points
elsewhere). The disc itself is not redistributed here -- `emu/traces/README.md`.

**It needs 128K, and that is now confirmed on hardware.** ReSeT #10 selects
RAM banks `$C0` and `$C4`-`$C7`, which is 6128-style expansion RAM — so on a
464 it needs an expansion and will not run on the bare machine. It plays
correctly on a 464 with [Revaldinho's RAM
expansion](https://youtu.be/uOQfZ--aUxk) and this card's PlayCity emulation:
real third-party software, on real hardware, through the firmware's chips.

## Under speech

PlayCity and speech play **together**, and the reason is worth stating because
it is not a feature anyone added. `audio_mix_fill()` sums four sources per
sample — DECtalk, the SP0256, LambdaDrum and PlayCity — so they mix by
construction; and `|PLAYCITY` is *not a mode*, because the card answers
`&F8xx` whatever mode it is in. So the CPC can be in DECtalk mode, speaking,
while the chips hold a chord. Two further things make it easy from BASIC:
`|SAY` hands the line over and **returns** (the card speaks on core 1), and a
PlayCity note **sustains** until it is changed, so a chord costs three writes
and then nothing.

There are two demos: `PCDTALK.BAS` uses `|SAY`, and `PCSPO.BAS` uses `|SPO`
— the card's own letter-to-sound in the SP0256's 1985 voice. Both calls
return before the speech is over, so both demos pace their notes themselves;
"Under speech, and what |SPO actually does" below has how that was settled.
`PCSPO.BAS` also covers the case `|SPO` gets right and is easy to assume
wrong — in `|EMUSSA1` the letter-to-sound's allophones are spoken by
*DECtalk*, because which voice renders allophones is the mode's business.

**The catch is headroom, not cycles.** Each source on its own very nearly
fills the mixer's range before the clip — measured on the host:

| | peak of 32767 | rms |
|---|---|---|
| SP0256 speech | 32,193 | 2,627 |
| LambdaDrum | 32,512 | 7,125 |
| PlayCity, ReSeT #10 | 31,581 | 4,088 |

The rms figures are what mix comfortably; the peaks are what collide. Music at
amplitude 13 under speech clips on the loud syllables, and at 8 it does not,
which is what `PCDTALK.BAS` option 4 plays both ways. `audio_mix_probe()` now
measures PlayCity beside the other three, because it is the one source the CPC
can start *without the card being told* — so music under speech is the one
combination that can appear unannounced, and the probe is where to look before
blaming the speech path.

## On the card

**On video:**

* [The PlayCity feature test](https://youtu.be/MEFUrOFwrFc) — the RSXs, the
  clock, six channels, and the two BASIC demos.
* [ReSeT #10 on a 464](https://youtu.be/uOQfZ--aUxk) — the author's own music
  disc, with Revaldinho's RAM expansion supplying the banks it needs.

It works. `ARKOSPC.DSK` from the author's own archive -- a machine-code Arkos
player driving the PlayCity chips -- plays correctly through the emulation on
a real 464, with 45,504 matched writes, `playcity peak 6793` and no starved
reads. That is real PlayCity software, not our own test pattern.

Two faults had to be fixed first, and both are worth keeping in mind.

**The watcher's ISR dropped every &F8xx write.** `cpc_bus_poll()` called
`playcity_bus_write()` faithfully and was never handed one, because the ISR
only queues what the drain acts on and PlayCity was not in that list -- it is
not in `ports[]`, since nothing reads it. The counters said so plainly
(`foreign I/O filtered in the ISR: 523522` against `matched writes: 188`) but
nothing in the PlayCity path could report a fault, because none of it ran.
The ports now live in `playcity.h` behind `playcity_is_port()`, which the ISR
and the decode share.

**Six channels per sample costs more than the fill chunk was sized for.**
Measured on the card: `main loop` 9.88 us idle, **13.10 us with one chord
sounding** -- past the 10.25 us the CPC's fastest read loop comes round in.
Whether that matters depends on something the emulation cannot see: *is the
CPC fetching from the card?* The Arkos player disables the upper ROM and runs
from RAM, so at 13.55 us it starved nothing and sounded perfect. BASIC with
this ROM banked in fetches on every instruction, so `PCDTALK.BAS` crashed the
CPC and then came back as stuttering speech with no music. Hence two changes:
the fill chunk halves while PlayCity is contributing, and `playcity_mix()` now
renders only when an amplitude register is actually non-zero -- `touched`
alone was too generous, and since `PCDTALK.BAS` sets the clock in its header,
every run was paying the full six-channel cost for silence.

**And it has now been heard.** `PCDTALK.BAS` and `PCSPO.BAS` both play
PlayCity under speech on the card -- the thing those two changes were for --
and it is in [the feature test](https://youtu.be/MEFUrOFwrFc). When this was
written the boot greeting was *not* evidence of it -- `greet.c` played its sung
line, the gong and the chords in sequence. It has since put the chords under
the singing (the duet in `greet.c`), but the demos are where the two sources
genuinely mix, and the section below is what writing them taught.

## Under speech, and what |SPO actually does

`PCDTALK.BAS` and `PCSPO.BAS` on the demo disc put PlayCity and speech
together. They have to be written differently, and the difference was settled
on the card rather than by reading the code:

* **`|SAY` returns immediately** and DECtalk goes on talking on core 1, so
  BASIC can play notes while the words come out.
* **`|SPO` also returns before the word is spoken.** Its `waitidle` gives up
  as soon as the status bit reads ready, which in SSA-1 mode is almost at
  once. The program's first version assumed it blocked and let the loop run
  at its own speed, so the whole arpeggio was over while the speech was still
  queued. Both demos now pace their notes explicitly — `nd` at the top of
  `PCSPO.BAS` is the one number to turn.

A PlayCity note **sustains** until it is changed, so a chord under speech
costs three writes and then nothing at all.

**Headroom is the limit, not cycles.** Each mixer source alone nearly fills
the range before `audio_mix_fill()` clips — speech peaks at 32,193 of 32,767,
LambdaDrum 32,512, ReSeT #10 31,581 — so music at amplitude 13 under speech
clips on the loud syllables where 8 does not. Option 4 of `PCDTALK.BAS` plays
the same line both ways. `audio_mix_probe()` (console `a`) reports PlayCity
beside the other three, because it is the one source the CPC can start
*without the card being told*.

One exception: **Amdrum direct mode silences it.** `audio_mix_direct(true)`
aborts the mixer's DMA so the bus ISR can write the PWM compare register at
the instant of the CPC's write; nothing is mixed then, PlayCity included.

## Sources

* [PlayCity, CPCWiki](https://www.cpcwiki.eu/index.php/PlayCity) — ports,
  CTC channel assignments, the detection routines, the CTC/YMZ clock table
* [Software Supporting PlayCity](https://www.cpcwiki.eu/index.php/Software_Supporting_PlayCity)
  — the software list; ReSeT #10 and Bad Arnold are the 6-channel ones
* `Playcity_examples.zip`, linked from both pages: the card author's own CTC
  examples, a PlayCity Arkos player, and **ReSeT #10** as `ReSeT10.dsk` with
  full source. `supergrafx.i` in it is the authoritative port map and is the
  only place the CTC channel 0 input frequency is stated. CPCWiki answers 403
  to anything but a browser; the file is readable through the Wayback Machine
  at `web.archive.org/web/20171022212710/http://cpcwiki.eu/imgs/1/1a/Playcity_examples.zip`
  (take the 2017 revision — its changelog is "the ports were inverted in the
  examples")
* [Play2CPC, CPCWiki](https://www.cpcwiki.eu/index.php/Play2CPC)
* Arkos Tracker 2, `players/serial/z80/sources/PsgCpc_PlayCity.asm` and
  `players/playerAky/sources/z80/tester/PlayerAkyTester9Channels_PlayCity_CPC.asm`
  — the audit above, and the exact clock table

CPCWiki sits behind Cloudflare and will not serve an automated fetch; the
pages above were read from a browser-saved copy.
