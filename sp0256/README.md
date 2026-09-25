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

## Interface for stage 2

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
