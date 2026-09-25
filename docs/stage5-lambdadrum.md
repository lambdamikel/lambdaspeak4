# Stage 5 — LambdaDrum without the EEPROM

**Implemented.** `sp0256/src/lambdadrum.{c,h}` is the engine,
`firmware/drum_store.c` the flash-backed store, and
`sp0256/host/drum_demo.c` renders it without hardware. The figures below are
measured, not estimated.

LambdaSpeak 3's autonomous PCM mode needs a 128 KB SPI EEPROM because an
ATmega644 has 64 KB of flash and 4 KB of RAM, and nowhere to put samples. That
constraint is what goes away, not the feature.

## What LambdaSpeak 3 actually does

Reverse-engineered from `lambdaspeak.c` (`eeprom_pcm_play_mode`), because the
manual documents the modes but not the wire format.

Enter with `&FA`–`&FD` for one to four channels. Then **every parameter byte is
preceded by a `0`**, which acts as the separator and is why page 0 cannot hold
samples:

```
0, channel   0, startPage   0, nPages   0, speed
```

| Field | Meaning |
|---|---|
| `channel` | 1..N, or **8** = fire an SP0256 allophone (the `startPage` byte is the allophone), or **255** = leave the mode |

Channel 8 is only the SP0256 escape in the four-channel modes, where 8 can
never be a voice number. Note mode has eight voices, so there 8 is voice 8.
| `startPage` | sample start, byte address = `512 × startPage` |
| `nPages` | length; end address = `512 × (startPage + nPages)` |
| `speed` | playback pitch, see below |

Because 0 is the separator, **no parameter can be 0**. That is why page 0
cannot hold samples, and it is also why the sample number in note mode is
1-based on the wire and why velocity runs 1..255 and cannot be omitted — the
parser has no other way to know a command has ended.

Sample data is unsigned 8-bit with **127 as silence**, which is also the byte
you pad a part-used page with. Channels are mixed by straight summation:

```c
pcm_sum = 127 + pcm1 + pcm2 + pcm3 + pcm4;   /* each already sample-127 */
if (pcm_sum > 254) out = 254; else if (pcm_sum < 0) out = 0; else out = pcm_sum;
```

so four loud voices clip, and that clipping is part of how it sounds.

## Why `speed` was never any good

`speed` is an inter-sample delay counted in Timer 2 ticks. Timer 2 runs at
F_CPU / 8 = 20 MHz / 8 = 2.5 MHz, so

```
playback rate = 2 500 000 / speed
```

Two separate problems follow.

**It is a 1/n series, not a musical scale.** The gap between adjacent `speed`
values widens as the rate climbs:

| `speed` | rate | gap to next `speed` |
|---:|---:|---:|
| 255 | 9 804 Hz | 6.8 cents |
| 156 | 16 026 Hz | 11.1 cents |
| 125 | 20 000 Hz | 13.9 cents |
| 78 | 32 051 Hz | 22.3 cents |
| 39 | 64 103 Hz | 45.0 cents |
| 20 | 125 000 Hz | 88.8 cents |
| 10 | 250 000 Hz | 182.4 cents |

A semitone is 100 cents. Playing a chromatic scale from a 16 kHz-rooted
sample, the worst error in each octave — `drum_demo --pitch` prints this:

| octave above the root | worst legacy error | note mode |
|---:|---:|---:|
| 0 | +7.6 cents | ±0.07 cents |
| 1 | +17.0 cents | ±0.07 cents |
| 2 | −27.4 cents | ±0.07 cents |
| 3 | +58.9 cents — audibly out | ±0.07 cents |
| 4 | +158.9 cents — the wrong note | ±0.07 cents |

So the first two octaves are usable and it degrades from there, reaching more
than a semitone of error by the fourth.

**And nothing anchored it to the sample.** `speed` has no defined relationship
to the rate a sample was recorded at, so "play this 16 kHz sample at its proper
pitch" had no answer — you found a value by ear.

## Replacement

A 16.16 fixed-point phase accumulator, which is what the AVR could not afford
and the RP2350 does not notice:

```c
inc    = (uint32_t)((target_rate / (double)output_rate) * 65536.0);
phase += inc;
sample = data[phase >> 16];
```

Pitch resolution becomes about a thousandth of a cent, and *any* rate is
reachable. Three ways to ask for one, of increasing comfort:

**1. Legacy — `&FA`–`&FD`, unchanged.** `speed` maps to `2 500 000 / speed`, so
existing software and disks behave exactly as they always did, quirks included.

**2. Calibrated Hz — `&B0`–`&B3`** for one to four channels (`&80`–`&BF` is
almost entirely unused in LambdaSpeak 3). Same wire shape, but the fourth byte
is **rate ÷ 125 Hz**:

| byte | rate | |
|---:|---:|---|
| 64 | 8 000 Hz | |
| 88 | 11 000 Hz | ≈ 11.025 kHz |
| 128 | 16 000 Hz | the LambdaDrum kit rate |
| 176 | 22 000 Hz | ≈ 22.05 kHz |
| 255 | 31 875 Hz | |

One byte, and now it means something: say 128 and a 16 kHz sample plays at its
recorded pitch.

**3. Notes — a sample table.** A keyboard needs to know each sample's *native
rate* and *root note*, which raw pages cannot carry. So keep a small table in
flash, uploaded once:

```c
struct { uint8_t start_page, n_pages; uint16_t native_rate; uint8_t root_note; } samples[64];
```

Entered with `&B8`, eight voices. A note costs four bytes instead of page
arithmetic in BASIC:

```
0, channel   0, sample   0, note   0, velocity
```

and the device computes `native_rate × 2^((note - root)/12)`. Velocity scales
the voice before summing — one multiply per voice per sample, free on a
Cortex-M33 and impossible on the AVR.

With that, four voices is an arbitrary limit: eight or sixteen cost a few
hundred thousand operations a second. Worth moving the output to 10-bit PWM
(150 MHz / 1024 = 146 kHz carrier, still far above hearing) to leave headroom
for summing that many voices before the clip.

## Storage

The RP2350 has **no EEPROM**. Its 8 KB of OTP is one-time programmable and
meant for boot configuration, so it is no use here. The storage lives on the
module: the PGA2350 carries **16 MB of QSPI flash** and **8 MB of PSRAM**.

- Reserve the top **128 KB** as pages 0–255 × 512 bytes, numbered exactly as
  the EEPROM was, so legacy software is unaffected.
- Page numbers are one byte, so 128 KB is the protocol's ceiling — but 16 MB
  allows **banks**, selected by a control byte. 128 banks, if you wanted.
- Uploads are buffered **one 4 KB sector at a time**, not as a whole 128 KB
  image: a full-size RAM buffer would cost a quarter of the chip's SRAM
  permanently, for something that only happens during an upload. Neither core
  may execute from flash while it is being written and DECtalk runs from flash
  on core 1, so the write parks core 1 through `multicore_lockout` and disables
  interrupts around the erase and program.
- PSRAM is the alternative for volatile, zero-wear use during a session.

Reading is memory-mapped and cached rather than an SPI transaction per byte,
which is what capped the EEPROM at "16 kHz possible". That ceiling disappears.

## One difference from the original

LambdaSpeak 3 set a voice to 127 when it was triggered and only replaced that
with real sample data once the inter-sample timer first elapsed. Since 127 is
full scale away from silence in the mixing arithmetic, every trigger began
with a step — an audible tick. The replacement starts at the sample itself.

## Bandwidth

The mixer runs at 22050 Hz, not DECtalk's native 11025, and LambdaDrum is
the reason. A kit is recorded at 16 kHz and carries real content to 8 kHz --
measured on the demo kit, 23% of its energy is above 5.5 kHz, most of it the
hi-hat. An 11025 Hz mixer would not merely lose that: sample playback with
nearest-neighbour lookup folds it back down, so 7 kHz would reappear as a
4 kHz rattle.

LambdaSpeak 3 had no such limit, because its PCM loop drove the PWM at the
sample's own rate. Running a 16 kHz kit through an 11025 Hz mixer would have
been a step backwards from a 2018 board.

Playback also interpolates between neighbouring sample bytes rather than
taking the nearest, which is what stops resampling from aliasing when a
sample is pitched down. Two loads and a multiply per voice.

## And then MIDI

MIDI IN is already wanted on this board. Note mode plus MIDI IN makes
LambdaSpeak 4 a playable PCM sampler — from a keyboard directly, with the CPC
sequencing it or not involved at all.
