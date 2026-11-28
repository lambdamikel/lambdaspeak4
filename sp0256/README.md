# SP0256-AL2 emulation on RP2350

Stage 1 of LambdaSpeak 4: a faithful SP0256-AL2, the allophone speech chip used
by the Amstrad SSA-1 and the DK'tronics synthesiser.

The LPC engine is [GmEsoft's](https://github.com/GmEsoft/SP0256_CTS256A-AL2)
(GPL-3), derived from Joe Zbiciak's Intellivoice emulator — a real LPC
reconstruction of the chip's 2 KB mask ROM, not recorded samples. See
[`vendor/README-VENDOR.md`](vendor/README-VENDOR.md).

The SP0256 runs at its own rate: with the usual 3.12 MHz crystal it emits
`3120000 / 2 / 156` = **10 000 samples per second**, and 12 820 at the
DK'tronics card's 4 MHz. The firmware resamples that into its 22 050 Hz output
mix (`src/audio_mix.c`), which DECtalk and the drums share.

## Render a WAV, no hardware needed

```sh
cd host && make
./render_wav out.wav --demo            # a few test phrases
./render_wav out.wav --sweep           # all 64 allophones in order
./render_wav out.wav HH1 EH LL OW      # by name
./render_wav out.wav 27 7 45 53        # or by number
```

The sweep is the regression test: 64 allophones, of which exactly **59 are
audible** — PA1 to PA5 are pauses. Record the same sweep from a real
SP0256-AL2 and the two should line up.

## Firmware

The card's firmware is [`firmware/`](../firmware/), which builds
`lambdaspeak4.uf2` from these sources; see
[`docs/firmware.md`](../docs/firmware.md).

The CMake project in this directory is the stage-1 bring-up target and is no
longer maintained. Its source list predates the disc controller, LambdaDrum,
LED, serial and NRL text-to-speech modules that `ls4_proto.c`, `cpc_bus.c` and
`audio_mix.c` now call, so it no longer links. It was built with:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # PGA2350 by default
cmake --build build                                       # -> build/sp0256_pico.uf2
```

`-DPICO_BOARD=pico2` and `-DPICO_BOARD=pico` also built.

Audio is 8-bit PWM on **GPIO 32** (override with `-DAUDIO_GPIO=n`; GP8 to GP23
are the address bus). In stage 1 it was meant for an RC filter into a
PAM8403-style amplifier; the card itself has the filter and a line out, and
no amplifier.
The sample clock is a **DMA pacing timer**, not a software timer: at 22 050 Hz,
interrupt jitter would be audible, and the whole point is to sound like the
chip it replaces.

The stage-1 image has a USB serial console that takes allophones by name or
number, plus `demo`, `sweep`, `list` and `help`, and says "hello" at power-up.

## What it costs

| | |
|---|---|
| Flash | ~44 KB, of which 4 KB is the mask ROM |
| RAM | ~4 KB |
| Worst stack frame | 296 bytes |
| CPU | one 10 kHz LPC filter — negligible |

That leaves essentially the whole chip for DECtalk, Amdrum and the bus
interface.

## Stage 2: the CPC side

`ls4_proto.c` is the `&FBEE` control-byte dispatcher, and it has no hardware
dependency, so it can be driven from a PC:

```sh
cd host && make
./cpc_stream out.wav --hello              # &E2 then HH1 EH LL OW
./cpc_stream out.wav E1 1B 07 2D 35 03    # DK'tronics mode, by hand
```

It polls the status byte before every write, exactly as CPC software does, and
reproduces LambdaSpeak 3's documented indicators for SSA-1 SP0 mode:

| | |
|---|---|
| idle | `0xBF` = **191**, the documented READY (128) with bits 5..0 high |
| speaking | `0x3F` = **63**, the documented BUSY (0) with bits 5..0 high |

That falls out of the bit mapping rather than being hard-coded: bit 7 is SBY,
bit 6 is `/LRQ`, and `/LRQ` is active low on a real SP0256. Bits 5..0 are
`SP0_FLOAT` in `ls4_proto.c`: LambdaSpeak 3's CPLD never drives them, so they
float high on the CPC's bus, and software that reads the whole byte -- Amstrad's
SSA-1 demo disc, *Roland in Space* -- notices. DK'tronics mode swaps the two
bits and so reads `0x7F` when idle; LambdaSpeak 3 documents 255 there, but also
notes that only BUSY matters to the software. The DK'tronics software and the
SSA-1 *Roland in Space* both passed on the CPC 464 in the regression pass of
2026-11-04.

`cpc_bus.pio` is the bus interface. It has run on a CPC 464 since 2026-10-16.
Writes are captured only in I/O cycles -- the watcher waits for `/IORQ`, so
memory writes never reach it -- by sampling repeatedly while `/WR` is low and
pushing the last sample taken inside the pulse, because a Z80 does not drive
valid data until late in the cycle. Reads are answered by one state machine
per port address -- `&FBEE`, `&FAEE`, `&FBFE` -- because matching three
addresses in one state machine does not fit PIO's two scratch registers.

The write watcher is 8 instructions on one state machine in pio2, beside
`rom_select` (17 instructions, `rom_emu.pio`), which drives the fast ROM
select. The read
responder is 17, run by three state machines in pio0, which it shares with the
15-instruction ROM responder in `rom_emu.pio` -- 32 of the block's 32
instructions -- because both drive the data buffer's DIR pin and a GPIO has one
owner. pio1 is free.

## Stage 3: Amdrum

```sh
./cpc_stream out.wav --amdrum
```

The original Amdrum is a latch and a DAC on the data bus: there is no sample
clock, the CPC's `OUT &FFxx` **is** the sample, at whatever rate its Z80 loop
manages. So Amdrum mode stops the DMA pacing and writes the PWM level directly
on each bus write, rather than resampling into the 22 050 Hz mix.

Routing is checked on the host, since `ls4_audio_sample()` is a weak symbol the
test harness overrides: the demo renders a 440 Hz tone and a decaying noise
burst through the same routing the firmware uses, and confirms that &FFxx
writes arriving *outside* Amdrum mode reach nothing at all.

The level is set by the bus write interrupt in `cpc_bus.c`, the instant an
`&FFxx` write arrives, through the compare-register pointer `audio_mix.c`
publishes. It used to go through `cpc_bus_poll()`, which delivered the CPC's
evenly spaced writes in clumps whenever the main loop came round. The poll
still sees every write, but only to count it and feed the level meter -- so the
host check above covers the routing, not the timing.

## Interface for the other stages

`sp0256_speak.h` is what the CPC side talks to:

```c
sp0256_speak_init();
sp0256_speak_push(allophone);     /* what an ALD write does   */
sp0256_speak_lrq();               /* Load ReQuest status line */
sp0256_speak_sby();               /* StandBy status line      */
sp0256_speak_next_sample();       /* one 10 kHz sample        */
```

`LRQ` and `SBY` are the two lines CPC software polls through `&FBEE`. The SSA-1
reports SBY in bit 7 and LRQ in bit 6; the DK'tronics reports them the other way
round — see the mode decoding in LambdaSpeak 3's CPLD.

Note `sp0256_speak_lrq()` reports busy while the local queue is still draining,
so a multi-allophone utterance looks like one continuous phrase to the CPC
rather than exposing the gaps between loads.
