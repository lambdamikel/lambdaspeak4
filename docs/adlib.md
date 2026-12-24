# The AdLib / OPL3 mode

The card plays Yamaha's FM chips: an OPL2 (YM3812, the AdLib's) and an OPL3
(YMF262), 18 channels and 36 operators, in software, mixed with everything
else the card makes. The Christmas demo, `disk/lambdaspeak-xmas.dsk`, shows it
off together with DECtalk: [on video](https://youtu.be/X9aQMEjs74c).

**Status, 2026-12-24:** played on a real CPC 464 with BASIC and machine code,
and heard: "it sounds fantastic". No write was lost and no sample missing. With
the same firmware DECtalk, PlayCity (ReSeT #10), `CAT` and Roland in Space's
speech were tried on that 464 and work. The sound is also checked against ymfm.
Not tried: a 664 or 6128, an Ultraboost beside it, and software written for
other OPL3 cards.

## Whose it is

The FM code, `sp0256/src/opl3.c`, is the FM half of the OPL4 in **WacKEDmaN's
[Ultraboost](https://github.com/WacKEDmaN/Ultraboost)**, which follows
**Aaron Giles's [ymfm](https://github.com/aaronsgiles/ymfm)**. Both are BSD
3-Clause; the notices are in the file and have to go with every built `.uf2`.
WacKEDmaN put a licence on it because we asked. Thank you.

## The ports

| port | |
|---|---|
| `&FFC4`, `&FFC5` | register select, data: registers 0-255, all an AdLib has |
| `&FFC6`, `&FFC7` | register select, data: registers 256-511, an OPL3's second half |

The same as the Ultraboost, the AMSDAP and SymbOS. Always on; the console's
`OP0` turns it off and `OP1` on, until the next power-up.

* **Write only.** The status port at `&FFC4` is not answered, because all four
  state machines that can drive the data bus are taken (`cpc_bus.pio`,
  `rom_emu.pio`). A program that looks for the chip by its timers, SymbOS's
  Sound Daemon among them, will not find it.
* **Beside an Ultraboost** that is an advantage: both hear every write, and
  only the Ultraboost answers reads. Not tried.
* **Amdrum has the whole `&FFxx` page** while the card is in Amdrum mode, and
  the OPL3 hears nothing then.
* The peripheral reset, `&F8FF`, silences it. Switching the CPC off does not:
  a note that is held goes on, as with PlayCity.
* No OPL4 samples. Yamaha's YRW801 ROM will never be in this repository.

## How it runs

The bus interrupt stamps each write with the time and queues it; core 1, which
is DECtalk's, makes the sound and applies each write at its own time; the mixer
takes it from a ring. So the beat does not depend on what the card is doing.
The sound is 30 to 50 ms behind the CPC.

It is made at 44.1 kHz and filtered down to the card's 22 kHz. That doubles the
work, and this is why. What lies between the harmonics of a voice at 880 Hz
with a modulator at three times that, below 8 kHz:

| modulator level | ymfm | here | made straight at 22 kHz |
|---:|---:|---:|---:|
| -6 dB | -22.5 dB | -10.4 dB | -1.0 dB |
| -12 dB | -39.9 dB | -40.0 dB | -2.7 dB |
| -15 dB | -45.9 dB | -45.1 dB | -10.5 dB |
| -24 dB | -55.3 dB | -56.3 dB | -49.9 dB |

The first row is where it still differs: an extreme voice, high up, comes out
harsher than on the chip.

Measured on board A at 150 MHz, no CPC:

| | core 1 | samples missing | main loop |
|---|---:|---:|---:|
| silent | 0 % | 0 | 26.9 us |
| the Canon, drums and all | 39 % | 0 | 26.6 us |
| all 36 operators | 51 % | 0 | 26.4 us |
| the Canon and DECtalk | 43 % | 0 | 28.9 us |

DECtalk had no gaps over the Canon, and one of 4 ms over all 36 operators.

One gap in the music is known: over 15 minutes with the Christmas demo on the
464, 88 samples were missing, 4 ms in all. Core 1 had fallen 31 ms behind,
probably while DECtalk started a long sentence, and the ring holds 17 to 29.

## Against ymfm

The same register writes into both, over 50 cases: every waveform, feedback,
multiple and key scaling, four-operator voices, drums, tremolo, vibrato, slow
and fast envelopes. Level and spectrum agree within 0.15 dB in nearly all of
them; the drums' noise within 0.6; the slowest attack there is comes out 1 dB
low. Over the whole Canon: level 0.06 dB, spectrum 0.10 dB.

One thing was wrong and is fixed: slow attacks took 15 % too long, because the
chip rounds each step up and a smooth curve does not (`op_env`).

`sp0256/host/opl3_test` keeps it that way, with ymfm's figures written into it.

## Trying it

* **Without a CPC**, on the console: `OPT` plays the Canon, `OPX` stops it,
  `OPS` prints the load, `OPL` holds all 36 operators.
* **On a CPC**, `disk/lambdaspeak-adlib.dsk` (built by `disk/adlib/mkadlib.py`):
  `RUN"OPL"` plays a note, two scales, a chord and drums with nothing but
  `OUT`; `RUN"CANON"` plays the Canon in machine code. `disk/adlib/oplay.asm`
  describes the stream it plays.
* **From your own BASIC**, start a note on a channel that has gone silent. The
  pitch is two registers, `&A0` and `&B0`, and BASIC takes 11 ms from one to the
  other; a note still ringing on that channel gets half of the new pitch
  meanwhile. Going from F to G that is nearly an octave down, and Mike heard it
  at once. A real AdLib does the same.

## The memory it needed

DECtalk uses 84 KB of heap, v1.0.3 had 88, and the SDK's `malloc` stops the
card when it runs out, so the first build of this hung at boot. The queue of
lines waiting for DECtalk was 32 KB of that; it is 12 KB now, stored end to
end, and holds 60 lines of 200 characters (`firmware/dectalk_speak.c`). DECtalk
now takes 49 of 57 KB. The line being spoken also no longer sits on core 1's
2 KB stack, which it used to fill by itself. The console's `M` reports both.
