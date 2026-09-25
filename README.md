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

**Stage 1: SP0256-AL2 emulation — working.**

- [`sp0256/`](sp0256/) — the emulation, building for both the PGA2350 and a
  plain Pico 2, plus a host renderer that produces WAVs with no hardware
  attached.

Nothing else is started yet.

## Licence

GPL-3, matching LambdaSpeak 3. See [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
for the provenance of the vendored SP0256 core.
