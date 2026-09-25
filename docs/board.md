# The board

Nothing here has been built. This is the pin assignment and parts list the
firmware actually implies, written down so a schematic can follow it.

## Pin assignment

The RP2350B in the PGA2350 has 48 GPIO. The CPC bus takes 30 of them and
everything else lives from GP32 up.

| GPIO | Signal | Notes |
|---|---|---|
| GP0–GP7 | D0–D7 | through a 74LVC245, direction from GP27 |
| GP8–GP23 | A0–A15 | input only; **must stay consecutive** |
| GP24 | /IORQ | |
| GP25 | /RD | |
| GP26 | /WR | |
| GP27 | DIR | 1 = the '245 drives the CPC |
| GP28 | ROMRD | /ROMEN AND A14 AND A15, made by a gate — see below |
| GP29 | ROMDIS | output, high to silence the CPC's internal ROM |
| GP30 | UART TX | serial mode: MP3 module, FTDI, or MIDI OUT |
| GP31 | UART RX | serial mode: MP3 module, FTDI, or MIDI IN |
| GP32 | AUDIO | 8-bit PWM, into an RC filter |
| GP33/GP34 | SDA/SCL | DS3231 real-time clock |
| GP35–GP42 | LED0–7 | the bar that `&F0` writes to |
| GP43–GP47 | — | spare |

Two constraints are not negotiable, because PIO depends on them. A0–A15 must
be consecutive from GP8, since one `IN` snapshots the whole address; and
D0–D7 must be consecutive from GP0, since one `OUT` drives the whole byte.

**GP16 is A8, not audio.** It is the obvious pin to reach for and it is in
the middle of the address bus; a PWM output there fights the address buffer.

## The one gate

`ROMRD = /ROMEN AND A14 AND A15`, as a single logic function, before it
reaches the chip.

The CPC asserts /ROMEN for **lower**-ROM reads as well as upper, and this
card answers only for the upper ROM, so all three conditions have to be true
at the same instant. A PIO state machine can wait on one pin level but has no
way to test a conjunction of three, and doing it in a CPU would spend the
whole 250 ns budget. Conventional CPC ROM boards decode it the same way.

One 74LVC1G11 three-input AND with /ROMEN inverted by a 74LVC1G04, or a
single configurable gate such as a 74LVC1G97. Two SOT-353 parts at most.

It could be avoided. PIO can capture the address, shift A14/A15 out of it and
compare them against a constant, at a cost of about five instructions —
33 ns at 150 MHz, which the budget would bear. It would need a second scratch
register, which collides with the pointer trick the DMA path depends on, and
it puts more untested logic in the one place that is hardest to debug. The
gate is the safer first board; the gateless variant is a revision to make
once the timing is known rather than guessed.

## Level shifting

The CPC bus is 5 V and the RP2350 is not 5 V tolerant, so every line from the
edge connector goes through a buffer. 74LVC parts have no clamp diode to VCC,
so a 3.3 V-powered 74LVC input tolerates a 5 V swing — which is what makes a
one-sided translation possible without a dedicated level shifter.

| | |
|---|---|
| 74LVC245 | D0–D7, bidirectional, DIR from GP27 |
| 74LVC16245 | A0–A15, input only, /OE tied low |
| 74LVC245 | /IORQ, /RD, /WR, /ROMEN, A14, A15 in; ROMDIS out |

SOIC or TSSOP for these is fine; everything else stays hand-solderable.

## Audio

One PWM pin into an RC filter into a PAM8403-class amplifier module. That is
the whole path, because DECtalk, the SP0256, LambdaDrum and Amdrum are all
summed digitally inside the chip — which is what removes LambdaSpeak 3's
summing op-amp and its ten-way routing DIP switch.

I2S was considered and not taken: it would need a codec, and nothing here is
better than 11 kHz 16-bit.

## Serial, MP3 and MIDI

One UART, on one header, as on LambdaSpeak 3 — where the MP3 module and an
FTDI cable already share it. Whichever is fitted is a board decision, since
the protocol exposes a single serial mode. There is GPIO spare for a second
UART if it ever grows a way to choose.

MIDI in wants an optocoupler (6N138 or H11L1) with the usual 220 Ω and
diode; MIDI out wants two 220 Ω resistors. No breakout board.

## Parts

| | |
|---|---|
| Pimoroni PGA2350 | RP2350B, 16 MB flash, 8 MB PSRAM, about $11 |
| 74LVC245 ×2, 74LVC16245 ×1 | bus buffers |
| 74LVC1G11 + 74LVC1G04 | the ROM gate |
| PAM8403 module | audio amplifier |
| DS3231 module + CR2032 | clock, and the temperature the `&D1` command speaks |
| Catalex MP3 module | optional, on the UART header |
| 6N138 or H11L1 | MIDI in |
| DIN-5 ×2 | MIDI in and out |
| 8 × LED + resistors | the `&F0` bar |
| 3.3 V regulator | from the CPC's +5 V |
| 50-way edge connector | CPC expansion |

## What flash holds

| | |
|---|---|
| 0 – 821 KB | firmware, of which about 400 KB is DECtalk's dictionary |
| … | free |
| −192 KB | four 16 KB expansion-ROM slots |
| −128 KB | the LambdaDrum sample store, pages 0–255 |

Both regions are uploaded over the protocol and survive a power cycle. The
ROM slots are 16 KB-aligned, which the PIO pointer trick requires.

## Before routing

Everything above comes from the firmware side. These are the CPC-side facts
it assumes and that have **not** been checked against Amstrad documentation
or a real machine — they are the schematic's job, not the firmware's.

1. **The edge connector pinout.** Nothing in this project has yet looked at
   which physical pins carry A0–A15, D0–D7, /IORQ, /RD, /WR, /ROMEN, ROMDIS,
   /RESET, +5 V and ground. The signal *names* here are right; the pin
   numbers are unknown.
2. **ROMDIS drive.** Whether the CPC wants it pushed high, wants an open
   collector, or wants a pull-down when no card drives it.
3. **/ROMEN's exact sense and availability** on the connector.
4. **Daisy-chaining.** Whether this card must pass the bus through to a
   second connector, which changes buffering and loading.
5. **Power budget.** An RP2350B at 150 MHz with DECtalk running, plus the
   amplifier, against what the expansion port's +5 V will actually give on a
   464 or 6128. This wants measuring, not estimating.
6. **Series resistors on D0–D7**, between the buffer and the connector, to
   bound the current if two drivers ever overlap.

One thing that *is* settled, and is worth knowing because it is a common
fault: the card does not respond during interrupt acknowledge. The read
responder needs /RD and /IORQ both low, and a Z80 interrupt acknowledge holds
/M1 and /IORQ low with /RD high, so it is excluded without needing /M1 wired
at all.

One thing to watch in the PIO, which a series resistor also covers: the data
buffer's direction pin and the RP2350's own pin directions change on adjacent
instructions, so for about 7 ns the buffer is enabled towards the CPC while
the chip's pins are still inputs. Brief and bounded, but it is real.

## Bring-up order

Each step needs only the one before it, and each has something on the host
side to check against.

1. Power, and the chip enumerating over USB.
2. Audio: `sp0256/host/render_wav` produces the same WAV the board should.
3. The CPC bus, reading and writing `&FBEE` — the first thing no host test
   can stand in for, and where `cpc_bus.pio` gets its first real test.
4. Speech: SSA-1 mode, then DECtalk.
5. LambdaDrum, after uploading a kit with `&FE`.
6. Serial, with an FTDI cable before an MP3 module.
7. The ROM, with `-DROM_HW_CPU_LOOP=ON` first — it proves the gate, the
   wiring and the image before the DMA chain is trusted.
