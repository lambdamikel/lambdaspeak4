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
| `channel` | 1..N, or **8** = fire an SP0256 allophone (the `startPage` byte is the allophone), or **9** / **10** = define sample n (LambdaSpeak 4 only, see below), or **255** = leave the mode |
| `startPage` | sample start, byte address = `512 × startPage` |
| `nPages` | length; end address = `512 × (startPage + nPages)` |
| `speed` | playback pitch, see below |

Channel 8 is the SP0256 escape in every mode except note mode: the legacy
modes, and the calibrated-Hz mode below even with eight voices selected,
where it leaves voice 8 unreachable. Note mode takes 8 as voice 8.

Channels 9 and 10 are LambdaSpeak 4's, and are how `|PCMDEF` tells note mode
what it uploaded: `0,9, 0,sample, 0,page, 0,pages` says where sample n lives
and `0,10, 0,sample, 0,rate/125, 0,root note` what it sounds like. The sample
number is 1-based, and the table is saved to flash on the second
(`sp0256/src/ls4_proto.c`, `drum_fire()`).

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

So the first two octaves would be usable and it degrades from there, reaching
more than a semitone of error by the fourth. That is the formula; the hardware
never got that far. Below `speed` 156 LambdaSpeak 3 ran flat out at about
16 kHz, and this card saturates at the same point, so in the legacy modes
nothing above a 16 kHz root is reachable at all — see *A limit that had to be
emulated* below. The rows under 156 in the first table describe the formula
only.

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

Pitch resolution becomes a few hundredths of a cent (one step is 0.34 Hz at
the 22050 Hz mixer rate), and *any* rate is reachable. Three ways to ask for one, of increasing comfort:

**1. Legacy — `&FA`–`&FD`, unchanged.** `speed` maps to `2 500 000 / speed`,
capped at 16 026 Hz (`speed` 156) as the real hardware was, so existing
software and disks behave exactly as they always did, quirks included.

**2. Calibrated Hz — `&C0`** followed by a voice count, one to eight. (This
was first planned as `&B0`–`&B3`, but `&80`–`&BF` is LambdaSpeak 3's parameter
space — `&Bx` is the voice.) Same wire shape, but the fourth byte is
**rate ÷ 125 Hz**:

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

Entered with `&C1` followed by a voice count, up to eight. A note costs four
bytes instead of page arithmetic in BASIC:

```
0, channel   0, sample   0, note   0, velocity
```

and the device computes `native_rate × 2^((note - root)/12)`. Velocity scales
the voice before summing — one multiply per voice per sample, free on a
Cortex-M33 and impossible on the AVR.

With that, four voices is an arbitrary limit: eight or sixteen cost a few
hundred thousand operations a second. Worth moving the output to 10-bit PWM
(150 MHz / 1024 = 146 kHz carrier, still far above hearing) to leave headroom
for summing that many voices before the clip. (Not done: note mode stops at
eight voices, `LD_MAX_VOICES`. The output did get finer on 2026-12-23, by
noise shaping rather than by a slower carrier: `sp0256/src/pwm_shape.h`.)

## Storage

The RP2350 has **no EEPROM**. Its 8 KB of OTP is one-time programmable and
meant for boot configuration, so it is no use here. The storage lives on the
module: the Core2350B carries **16 MB of QSPI flash** and **8 MB of PSRAM**.

- Reserve the top **128 KB** as pages 0–255 × 512 bytes, numbered exactly as
  the EEPROM was, so legacy software is unaffected.
- Page numbers are one byte, so 128 KB is the protocol's ceiling — but 16 MB
  allows **banks**, selected by a control byte. 128 banks, if you wanted.
  (Not built: there is one bank, and no bank-select byte.)
- Uploads are **staged in a 64 KB SRAM window** — the most one `|PCMUP` can
  move — not as a whole 128 KB image, which would cost a quarter of the
  chip's SRAM permanently. The window is burnt later, one sector per call
  with the calls spaced out, once the CPC has been quiet long enough not to be
  inside one of the card's RSXs. Committing each sector as it filled is what crashed a
  CPC running from a card-served ROM mid-upload (`firmware/drum_store.c`).
  Neither core may execute from flash while it is being written and DECtalk
  runs from flash on core 1, so each burn parks core 1 through
  `multicore_lockout` and disables interrupts around the erase and program.
- PSRAM is the alternative for volatile, zero-wear use during a session.
  (Not used for samples: the PSRAM holds the drive's disc image.)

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

MIDI IN is on this board. Note mode plus MIDI IN makes
LambdaSpeak 4 a playable PCM sampler — from a keyboard directly, with the CPC
sequencing it or not involved at all. (Built since: serial mode's realtime
monitor at MIDI baud — `&FF 30 6`, then `&FF 10` or `&FF 50` — plays incoming
note-ons through note mode's engine. See `docs/serial-and-midi.md`.)


## The Boss DR-660 kit, and why it did not fit

The [LambdaSpeak 3 tree](https://github.com/lambdamikel/LambdaSpeak3) carries
a real kit -- twelve Boss DR-660 voices, in both 11 kHz and 16 kHz versions,
under `cpc/samples/lambdadrum boss dr660/`.
Two things about those files are worth knowing.

**They are already in the store's format.** Despite the `.wav` extension they
are headerless raw unsigned 8-bit PCM with 127 as silence -- `bd.wav` opens
`7f 7f 80 80 7f ...` -- so nothing needs converting. `file(1)` calls one of
them an "RDI Acoustic Doppler Current Profiler", which is what happens when a
tool guesses from bytes that carry no header at all.

**The 16 kHz set does not fit, by 1 KB.** Twelve voices need 257 pages and
only 255 are usable, page 0 being the parameter separator. The obvious
responses -- drop a voice, or fall back to the 11 kHz set at 179 pages -- both
cost something real. Neither is necessary, because almost all of the excess is
*silence*:

| voice | raw | trimmed |
|---|---:|---:|
| cymbal | 58 pages | 34 |
| crash | 57 | 44 |
| ride | 42 | 34 |
| the other nine | 100 | 81 |
| **total** | **257** | **193** |

The last 200 ms of each cymbal sits within 1 of silence on a scale of 127.
`cymbal` alone carries 12 KB of it. `tools/kitloader.py` strips the trailing
silence -- keeping a 10 ms guard so nothing clicks, and padding back up to a
page boundary with 127 -- which brings the kit to 193 pages with 62 spare, at
full rate, with every voice intact and no decay shortened.

## The sample table had to go in flash

Note mode needs each sample's native rate and root note, and those lived only
in RAM. So the sample *data* survived a power cycle, sitting in flash where it
always was, while everything describing it did not: after a reset a perfectly
good kit looked like an empty table.

The table now occupies one 4 KB sector below the ROM images and their config
sector, which sit immediately below the store, so the page numbering legacy
software uses is untouched and nothing addressing pages 1-255 can reach it.
(It first went in the sector immediately below the store, which is the last
sector of the top ROM slot: every save erased a quarter of that ROM. See
`firmware/drum_store.c`.) The store owns it rather than mirroring
`lambdadrum.c`'s copy -- `ld_table_set()` writes the entry and pushes it into
the engine in the same call, so there is one source of truth -- and
`ld_table_load()` at boot restores it. Names are carried too, eight bytes an entry, which is what lets a
pattern say `hit("snare", ...)` instead of naming a page number that belongs to
whichever kit happens to be loaded.

Verified by reflashing, which wipes all RAM: the voices still answer by name
afterwards, and only the flash table can supply those.

## Measuring it rather than listening to it

`u` triggers the longest voice in whatever kit is loaded and times how long it
stays active. With the DR-660 kit that is `crash`: 44 pages at 16 kHz is
1408 ms, and it measured **1410**. The same check on the synthesised tone reads
415-418 against 416. Both would read half that if the output rate were wrong,
which is the one error here that sounds plausible rather than broken.

## The LambdaSpeak 3 demos, recovered

The programs were on `cpc/lambda/midefseq2.dsk` in the
[LambdaSpeak 3 tree](https://github.com/lambdamikel/LambdaSpeak3),
together with the DR-660 kit they drive: `DRUMMER.BAS` and `DRUMMER2.BAS`,
`DRUMLOAD.BAS`, and `SEQUENC2.BAS` -- "LambdaDrum BASIC Sequencer v2", a
sixteen-step sequencer with eleven drum tracks and an SP0256 track. A sibling
disk, `hidefseq1.dsk`, carries a higher-rate subset with `DRUMSEQ.BAS` and
`SEQUENC1.BAS`.

They are tokenised, so `tools/cpcbasic.py` was written to read them back.
Two details in Locomotive BASIC's format cost the most time:

* A variable reference is `0x02`-`0x0D`, then a two-byte slot BASIC fills in
  at run time, then the name -- and the name carries no length. It ends at the
  first byte with bit 7 set, and that byte is part of the name. So `pages` is
  `70 61 67 65 F3`, where `F3` is `'s' | 0x80`. Read as plain ASCII the tail
  looks like the operator `<=`.
* `0x1C` is hexadecimal. `AA 20 1C FF 11` is `MEMORY &11FF`, not
  `MEMORY 4607` -- and `&11FF` is just the value a program sets HIMEM to
  before `LOAD`ing a 35 KB sample at `&1200`, which is what the sample demos
  on `samples.dsk` do.

`disk/src/DRUMMER.BAS` is the 2019 demo ported, with the page table remapped
to the layout `tools/kitloader.py` produces. `disk/src/DRUM8.BAS` is the same
instrument in note mode: eight channels, round-robin so a cymbal is never cut
off, and no page arithmetic at all, because the card knows what each sample is.
`disk/src/HAL.BAS` speaks the HAL 9000 lines through DECtalk, which is how
LambdaSpeak 3 did it -- they were text in `HAL9000_defines.h`, never samples,
which is why they need no kit uploaded.

### A limit that had to be emulated, not just a formula

`DRUMMER.BAS` sends `speed` = 5. Taken at face value that is 2500000/5 =
500 kHz, and the pitch table above says 16 kHz needs about 156.

Both are right. `speed` really is a delay in Timer 2 ticks and Timer 2 really
ran at F_CPU/8 (`TCCR2B = 1 << CS21`), but the rate it asked for was often one
the hardware could not reach: the sample byte came out of a 25LC1024 over SPI,
one transaction per byte, in a polled loop. Below roughly `speed` 156 the delay
stopped mattering and the loop ran flat out at about 16 kHz -- which is why the
kit is recorded at 16 kHz, and why the demo calls itself a 16 kHz drum
computer.

Here the store is memory-mapped flash with no SPI transaction to slow it down,
so `speed` 5 would have been taken literally and played every sample 32 times
too fast: a click instead of a drum. The formula had been reimplemented
faithfully and the limit that made it usable had not. `ld_trigger_legacy()` now
saturates where LambdaSpeak 3 did, at `LD_LEGACY_TIMER_HZ / 156`, so the
pitch table above describes speeds of 156 and up and real hardware gave one
rate below that.
