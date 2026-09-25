# SP0256-AL2 emulation on RP2350

Stage 1 of LambdaSpeak 4: a faithful SP0256-AL2, the allophone speech chip used
by the Amstrad SSA-1 and the DK'tronics synthesiser.

The LPC engine is [GmEsoft's](https://github.com/GmEsoft/SP0256_CTS256A-AL2)
(GPL-3), derived from Joe Zbiciak's Intellivoice emulator — a real LPC
reconstruction of the chip's 2 KB mask ROM, not recorded samples. See
[`vendor/README-VENDOR.md`](vendor/README-VENDOR.md).

Audio runs at the chip's own rate: with the usual 3.12 MHz crystal the SP0256
emits `3120000 / 2 / 156` = **10 000 samples per second**.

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

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # PGA2350 by default
cmake --build build                                       # -> build/sp0256_pico.uf2
```

`-DPICO_BOARD=pico2` and `-DPICO_BOARD=pico` also build.

Audio is 8-bit PWM on **GPIO 16** (override with `-DAUDIO_GPIO=n`), meant for an
RC filter into a PAM8403-style amplifier. The sample clock is a **DMA pacing
timer**, not a software timer: at 10 kHz, interrupt jitter would be audible, and
the whole point is to sound like the chip it replaces.

A USB serial console takes allophones by name or number, plus `demo`, `sweep`,
`list` and `help`. The card says "hello" at power-up.

## What it costs

| | |
|---|---|
| Flash | ~44 KB, of which 4 KB is the mask ROM |
| RAM | ~4 KB |
| Worst stack frame | 296 bytes |
| CPU | one 10 kHz LPC filter — negligible |

That leaves essentially the whole chip for DECtalk, Amdrum and the bus
interface later.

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
| idle | `0x80` = **128**, the documented READY |
| speaking | `0x00` = **0**, the documented BUSY |

That falls out of the bit mapping rather than being hard-coded: bit 7 is SBY,
bit 6 is `/LRQ`, and `/LRQ` is active low on a real SP0256. DK'tronics mode
swaps the two bits and so reads `0x40` when idle; LambdaSpeak 3 documents 255
there, but also notes that only BUSY matters to the software, so that one waits
for *Roland in Space* on real hardware.

`cpc_bus.pio` is the bus interface. **It has not been near a CPC.** Writes are
captured by sampling repeatedly while `/WR` is low and pushing the last sample
taken inside the pulse, because a Z80 does not drive valid data until late in
the cycle. Reads are answered by one state machine per port address --
`&FBEE`, `&FAEE`, `&FBFE` -- because matching three addresses in one state
machine does not fit PIO's two scratch registers.

Together the two programs are 25 instructions and four state machines in a
single PIO block, leaving two blocks for Amdrum and the audio path.

## Stage 3: Amdrum

```sh
./cpc_stream out.wav --amdrum
```

The original Amdrum is a latch and a DAC on the data bus: there is no sample
clock, the CPC's `OUT &FFxx` **is** the sample, at whatever rate its Z80 loop
manages. So Amdrum mode stops the DMA pacing and writes the PWM level directly
on each bus write, rather than resampling into the 10 kHz speech path.

Routing is checked on the host, since `ls4_audio_sample()` is a weak symbol the
test harness overrides: the demo renders a 440 Hz tone and a decaying noise
burst through exactly the path the firmware uses, and confirms that &FFxx
writes arriving *outside* Amdrum mode reach nothing at all.

Still to do here: `&FFxx` currently goes through the CPU in `cpc_bus_poll()`.
That is about a microsecond against the ~66 us between writes, so under a
percent of a sample period -- fine, but a dedicated state machine feeding the
PWM by DMA would remove the CPU from the path entirely. It needs two state
machines rather than one, because matching the address and capturing the data
want different IN bases.

## Interface for later stages

`sp0256_speak.h` is what the CPC side will talk to:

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
