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
| 128 KB EEPROM sample store | dropped |
| — | optional second Pico as a **ROM emulator** for the RSX ROM |

MP3 module, RTC and the UART carry over unchanged. MIDI in/out is a candidate
addition (optocoupler and two resistors, no breakout board).

## Status

**Stage 1: SP0256-AL2 emulation — working**, verified by rendering all 64
allophones on a PC.

**Stage 2: CPC interface — protocol layer working, bus interface written but
untested.** The `&FBEE` control-byte dispatcher reproduces LambdaSpeak 3's
documented READY/BUSY indicators and is exercised from the host; the PIO bus
interface compiles and is reasoned through, but no CPC has seen it.

Everything lives in [`sp0256/`](sp0256/) for now and builds for the PGA2350 and
a plain Pico 2.

**Stage 3: Amdrum — routing working.** `&FFxx` writes drive the PWM directly,
with the sample clock stopped, as the original's DAC did. Verified on the host.

Next: DECtalk (stage 4).

## Licence

GPL-3, matching LambdaSpeak 3. See [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
for the provenance of the vendored SP0256 core.
