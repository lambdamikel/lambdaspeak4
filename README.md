# LambdaSpeak 4 (working title)

Modernising **[LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3)** for
the Amstrad / Schneider CPC: same capabilities, far less hardware.

The plan, in short:

| LambdaSpeak 3 | LambdaSpeak 4 |
|---|---|
| ATmega644 + XC9572 CPLD | one **RP2350B** (PGA2350, 48 GPIO) |
| Epson S1V30120 on a mikroBUS click board | **DECtalk Mini** on the same RP2350 |
| Optional real SP0256-AL2 | **emulated** SP0256-AL2 |
| CPLD decode + data latch | **PIO** — the CPLD disappears |
| PCM, SP0256 and Epson mixed in an op-amp | **mixed digitally**, one PWM output |
| 128 KB EEPROM sample store | **the top 128 KB of the module's flash** |
| — | **ROM emulation** for the RSX ROM, on the same chip |

MP3 module, RTC and the UART carry over unchanged — the MP3 module is driven
through serial mode, as it was. MIDI in and out share that UART, needing only an optocoupler and two
resistors -- no breakout board.

## Status

**Stage 1: SP0256-AL2 emulation — working**, verified by rendering all 64
allophones on a PC.

**Stage 2: CPC interface — protocol layer working, bus interface written but
untested.** The `&FBEE` control-byte dispatcher reproduces LambdaSpeak 3's
documented READY/BUSY indicators and is exercised from the host; the PIO bus
interface compiles and is reasoned through, but no CPC has seen it.

**Stage 3: Amdrum — routing working.**

**Stage 4: DECtalk — building and linking.** [`firmware/`](firmware/) is the
combined target: SP0256, the CPC bus, Amdrum and DECtalk in one image.

| | |
|---|---|
| Flash | 833 KB of the PGA2350's 16 MB, 397 KB of it DECtalk's dictionary |
| RAM | about 36 KB of 520 KB |

[`sp0256/`](sp0256/) remains the standalone harness, and still builds on its
own for a plain Pico 2.

**DECtalk is not vendored here** -- the core carries proprietary notices from
DEC, Fonix and Force. Point the build at your own checkout:

```sh
cd firmware
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DDECTALKMINI_PATH=/path/to/DECtalkMini
cmake --build build
```

**One audio path.** DECtalk, the SP0256 and Amdrum are mixed digitally and
leave on a single pin, so the summing op-amp and the ten-way routing DIP switch
are gone. Dropping `pico_audio_pwm` for the mixer also removed the 96 MHz clock
clamp its PIO program forced, so the chip runs at full speed.

**Stage 4b: the DECtalk-backed SSA-1 and DK'tronics modes (`&ED` / `&EC`) --
working.** An allophone stream is buffered and spoken by DECtalk. The
allophone mapping was reworked against the DECtalk core's own phoneme table
and against rendered audio: eleven of the 64 entries were wrong, the pause
codes had lost their durations entirely, and a stray space after every
allophone was breaking coarticulation across whole utterances. The details,
with measurements, are in
[`docs/allophone-mapping.md`](docs/allophone-mapping.md). `&ED` is also the
reset default, as it is on LambdaSpeak 3, so SSA-1 software speaks without
being configured first.

**Stage 5: LambdaDrum — working.** Polyphonic PCM sample playback, with the
128 KB EEPROM replaced by the top 128 KB of the module's flash, addressed by
the same page numbers so existing software is unaffected. A 16.16 phase
accumulator replaces the AVR's tick counter, which fixes the pitch: the
legacy `speed` byte could only land on 2500000/n, drifting 59 cents out three
octaves up, where note mode holds a tenth of a cent. Three ways to ask for a
pitch — legacy `&FA`-`&FD`, calibrated Hz `&B0`-`&B3`, and note-plus-velocity
`&B8` against a sample table. Eight voices rather than four, since the limit
was EEPROM bandwidth. [`docs/stage5-lambdadrum.md`](docs/stage5-lambdadrum.md)
has the reverse-engineered protocol and the measurements.

| | |
|---|---|
| Flash | 817 KB of 16 MB, plus 128 KB reserved for samples |
| RAM | 18 KB of 520 KB |

**Stage 6: the rest of the control-byte table — working.** Voice, volume,
speak rate and flush delay (`&8x`-`&Bx`), the getters and their 255-sync
handshake (`&C9`-`&CF`), the DS3231 clock (`&D1`-`&DD`), serial/UART (`&F1`)
and the sample store's upload, download and erase (`&F5`-`&FE`).
`sp0256/host/proto_test` checks them against what LambdaSpeak 3 documents.

Serial mode is also the MP3 player: the Catalex module is a UART device, so
there is no separate MP3 command group.

**Stage 7: expansion-ROM emulation — written, the DMA path unproven.** The
card carries TFM's RSX ROM itself. This was going to be a second Pico; it is
not, because the main chip already has A0-A15 and D0-D7 wired for the bus, so
it costs two pins rather than a chip. Answering inside a Z80 memory cycle
leaves no room for a CPU, so the path is PIO to DMA to DMA to PIO and never
touches a core. One small gate on the board supplies
`/ROMEN AND A14 AND A15`, because the CPC asserts `/ROMEN` for lower-ROM
reads too and PIO cannot test three pins at one instant.
[`docs/rom-emulation.md`](docs/rom-emulation.md) has the details and the
bring-up path. The image is **not vendored** -- it is uploaded over `&F6`.

**Stage 8: serial mode in full, and MIDI — working.** Serial mode turned out
to be a command language rather than a byte pipe, with an `&FF` escape, a
524-byte cursor-walked buffer, direct and buffered modes and a sixteen-entry
baud table. MIDI needed no subsystem of its own: baud index 6 is 31250 and
the realtime monitor sub-modes are what LambdaSpeak 3 already calls MIDI, so
the work was implementing serial mode properly. What is new is that at MIDI
baud, incoming notes play LambdaDrum samples directly, with the CPC not
involved. [`docs/serial-and-midi.md`](docs/serial-and-midi.md).

**Next: the board.** [`docs/board.md`](docs/board.md) is the pin assignment
and parts list the firmware implies, with a bring-up order.

**Rev 1 was sent to the fab on 2026-10-02** — routed, poured, DRC clean on
everything that matters, and still untested: nothing here has met a CPC. The
gerbers as ordered are the ones committed at `6d308fd`, which is what to diff
against when the boards arrive. [`docs/rev2.md`](docs/rev2.md) lists what is
already known to want fixing, what must be verified on the first prototype,
and the traps that cost time building it.

**Six more AY channels are reachable in firmware.**
[`docs/playcity.md`](docs/playcity.md) has the audit: PlayCity's sound ports
are all writes, the bus interface already captures every write with its full
address, and Arkos Tracker's replayer needs no interrupt. No hardware
change, no board space, no port conflict.

## What it replaces

Costed from both bills of materials, at what each takes to build today:

| | LambdaSpeak 3 | LambdaSpeak 4 |
|---|---:|---:|
| board parts | $80.78 | ≈ $20 |
| off-board modules | $42.00 | $7.00 |
| PCB | $10.00 | $10.00 |
| **total** | **≈ $133** | **≈ $37** |

Five parts account for nearly all of it — the **SP0256-AL2** at ~$50, the
**Epson S1V30120** TTS board at ~$35, an ATmega644P, an XC9572 CPLD with its
PLCC-84 socket, and a 25LC1024 EEPROM. **About $103 of silicon, replaced by
one $5 module.** A single vintage SP0256 now costs more than an entire
LambdaSpeak 4, which is the best argument there is for emulating it.

The detail, and what to trust in it, is in
[`docs/board.md`](docs/board.md#against-lambdaspeak-3).

## Wanted next

Nothing here is started; it is the list rather than a plan.

### `|SAYSPO, "This is the navy text to speech"`

`&ED` and `&EC` take allophone **bytes**, so the CPC has to spell everything
out in SSA-1 codes. The want is an RSX that takes English and has the
emulated SP0256 say it — and the point is that **neither the DK'tronics nor
the SSA-1 ROM should be needed**. Their `|SAY` is the only way to do this
today, and needing one of those ROMs fitted rather defeats emulating the
chip.

The algorithm is the **NRL letter-to-sound rules** (US Naval Research
Laboratory, Elovitz et al., 1976) — the same rules the 1985 Amstrad driver
implements, and the standard way English becomes SP0256 allophones.

**The rules have to be written fresh, and that is deliberate.** A CPC
program of Michael's already does this, but by *extracting* Amstrad's 1985
SSA-1 driver — relocating it, patching a `JP` over the routine that fed the
chip, and calling its rule engine as a subroutine. That works, and it is
third-party code. This repository carries no third-party binaries at all:
the same rule that keeps the DECtalk core and TFM's RSX ROM out of it, see
[`LICENSE-NOTE.md`](LICENSE-NOTE.md). The NRL report is a US Government
work, so the *rules* are free to reimplement; the 1985 *binary* is not.

**Where it lives is open.** In the firmware it costs the CPC nothing and
works from BASIC with no ROM fitted; in the RSX ROM the rule table sits in
the CPC's own memory and the firmware stays a speech engine.

None of this touches DECtalk, which has letter-to-sound rules of its own and
has always taken plain text.

## Reading the PIO

[`docs/pio-primer.md`](docs/pio-primer.md) explains what PIO is and how the
programs here work, taught from `cpc_bus.pio` and `rom_emu.pio` rather than
from toy examples -- including why the CPLD disappears, why the address and
data buses must be consecutive, and the shift trick that lets PIO build a
memory pointer with no arithmetic.

## Licence

GPL-3, matching LambdaSpeak 3 — see [`LICENSE`](LICENSE).

**The DECtalk core is not in this repository**, and neither is TFM's RSX
ROM. [`LICENSE-NOTE.md`](LICENSE-NOTE.md) says what is here, what is not,
and why; [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
has the provenance of the vendored SP0256 core.
