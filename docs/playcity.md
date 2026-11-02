# PlayCity — six more AY channels, in firmware

Researched 2026-10-02. Not implemented. Everything below is from CPCWiki's
PlayCity page and from Arkos Tracker 2's own replayer source, not from
memory.

**The conclusion first: this costs no hardware, no PIO and no board space,
and rev 1 can do it.** The only thing LambdaSpeak 4 cannot do is PlayCity's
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

## Why this costs nothing on rev 1

**No port conflict.** LambdaSpeak 4 answers on `&FBEE`, `&FAEE` and `&FBFE`
(`sp0256/src/cpc_bus.c`). PlayCity is `&F880`–`&F8FF` plus `&F984`/`&F988`.
Disjoint.

**No PIO.** The per-port read responders exist because *reads* must answer
within a microsecond. Every PlayCity sound port is a **write**, and the write
watcher already samples every write on the bus — one state machine, 32 bits
from `D0` up, so each FIFO word carries the data and the full 16-bit address
for every port on the machine. Recognising six more addresses is CPU-side
work. `pio0` is full; `pio1` has three spare and `pio2` four. None are
needed.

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

So **an Arkos-produced PlayCity tune plays on rev 1 hardware with no `/NMI`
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
but `docs/board.md` is explicit: on the Core2350B GP47 *reaches the header
**through** `R11`*, a 0 Ω link to `BOOTSEL`. So removing `R11` does not free
GP47 — it disconnects it from the header altogether. Left in place, GP47 is
the same header pin as `BOOTSEL`, which `SW4` pulls to ground; driving it
would fight the button and risk the bootloader at reset. Either way it is
unusable here, and on the PSRAM variants it is the chip select as well.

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
   GP47 --[1k]--| NPN base (2N3904/BC547) or N-FET gate (2N7002)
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

**Decide this with evidence**, not in advance: build the sound, run things,
see what refuses. The sound is free; the bodge costs a module modification
and CTC channel 1 emulation.

## The chip, written and in tune

`sp0256/src/psg.c` is the PSG itself — three tone channels, noise and
envelope, with the clock as a parameter rather than a constant because
PlayCity's is not fixed. `sp0256/host/psg_test` checks it the only way worth
checking a sound chip: by **rendering and measuring**, against the CPC's own
published note table rather than against my own arithmetic.

    middle C, period 239 at 1 MHz                  262.00 Hz   want 261.58
    A 440, period 142 at 1 MHz                     440.00 Hz   want 440.14
    C an octave up, period 119                     525.00 Hz   want 525.21
    the same period at the 2 MHz power-up clock    523.00 Hz   want 523.17
    clock index 1 is the CPC                       262.00 Hz   want 261.58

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
data bus — the exact opposite of the disc controller, which runs `pio0` out
of state machines before it starts.

`sp0256/host/playcity_test` drives it through the ports rather than calling
the chip, including the `dec b` that makes select and write one apart:

    left PSG at the 2 MHz power-up clock (an octave high)   524 Hz
    after the CTC clock sequence, middle C                  262 Hz
    a bare $01 does not change the clock                    524 Hz
    right PSG plays too, and independently                  440 Hz
    &F8FF resets both PSGs to silence                       0 loud
    &FBEE / &FF00 / &F881 are not PlayCity's                refused
    the boot peripheral reset alone does not look like use  still inactive

Three of those guard against mistakes rather than check features. A bare
`$01` to `&F880` must **not** be taken as a clock index — only the `$7F`
that selects the clock generator arms it, or ordinary CTC traffic would
retune the card mid-tune. `&FBEE` and `&FFxx` must be **refused**, or this
decode swallows the card's own port or Amdrum. And `&F8FF` is the CPC's
*generic peripheral reset*, which AMSDOS writes once at boot — so it resets
the PSGs but must not make the card look *used*, or every machine would
render six silent channels forever.

## Cross-checked against MAME's own PlayCity

MAME emulates a real PlayCity (`-exp playcity`), so the emulation can be
compared against an independent one instead of only against arithmetic. The
Arkos sequence was written straight to the ports from Lua — soft reset, clock
generator, registers — and MAME's audio recorded with `-wavwrite`, then
measured by counting zero crossings.

| | MAME's PlayCity | `psg.c` |
|---|---|---|
| clock index 1, period 239 | **261.3 Hz** | **262.0 Hz** |
| clock left unprogrammed, period 239 | **1046.1 Hz** | 524.0 Hz |

**The first line is the result**: two independent implementations, the same
register writes, agreeing to 0.3% on the note a CPC would actually hear.

**The second is a discrepancy and should not be glossed over.** With the clock
never programmed, MAME behaves as though the PSGs run at **4 MHz** where this
emulation uses the **2 MHz** that CPCWiki and Arkos's own frequency table both
give for the power-up state. One of them is wrong about real hardware and
nothing available here can say which — MAME may simply not be driving the CTC
divider in an expansion slot with no `CLK4` wired.

What makes it a footnote rather than a problem: **software that cares always
sets the clock.** The Arkos player writes `$7F` then an index before it writes
a note, and the un-programmed state is only what you hear if you poke
registers by hand before doing so — which is exactly what `PLAYCITY.BAS`
option 1 demonstrates. A tune sounds right either way. Worth settling against
the real board when one is to hand.

**Not tried on hardware.** The firmware builds with it — 873 KB, RAM
unchanged — but no CPC has played a PlayCity tune through it. The thing to
watch when one does is **cost**: six channels rendered per sample is real
work in `audio_mix_fill()`, and the console's `main loop: N us a pass` is
where it would show.

## Sources

* [PlayCity, CPCWiki](https://www.cpcwiki.eu/index.php/PlayCity) — ports,
  CTC channel assignments, the detection routines, the CTC/YMZ clock table
* [Software Supporting PlayCity](https://www.cpcwiki.eu/index.php/Software_Supporting_PlayCity)
  — **not yet read**; this is what decides the detection question
* [Play2CPC, CPCWiki](https://www.cpcwiki.eu/index.php/Play2CPC)
* Arkos Tracker 2, `players/serial/z80/sources/PsgCpc_PlayCity.asm` and
  `players/playerAky/sources/z80/tester/PlayerAkyTester9Channels_PlayCity_CPC.asm`
  — the audit above, and the exact clock table

CPCWiki sits behind Cloudflare and will not serve an automated fetch; the
pages above were read from a browser-saved copy.
