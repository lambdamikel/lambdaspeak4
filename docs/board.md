# The board

Nothing here has been built. This is the pin assignment and parts list the
firmware actually implies, written down so a schematic can follow it.

## The expansion connector

50-way MX4-compatible edge connector. Odd pins are 1..49, even 2..50, and the
ordering was taken from LambdaSpeak 3's own schematic and checked against
CPCWiki's pinout -- they agree.

Of the 50, thirty are used. Everything to do with bus mastering, interrupts,
refresh and the light pen is left alone.

| Pin | Signal | RP2350 | Through |
|---:|---|---|---|
| 1 | SOUND | — | optional: card audio into the CPC's own output |
| 2 | GND | — | ground |
| 3 | A15 | GP23 | U2 '16245 |
| 4 | A14 | GP22 | U2 '16245 |
| 5 | A13 | GP21 | U2 '16245 |
| 6 | A12 | GP20 | U2 '16245 |
| 7 | A11 | GP19 | U2 '16245 |
| 8 | A10 | GP18 | U2 '16245 |
| 9 | A9 | GP17 | U2 '16245 |
| 10 | A8 | GP16 | U2 '16245 |
| 11 | A7 | GP15 | U2 '16245 |
| 12 | A6 | GP14 | U2 '16245 |
| 13 | A5 | GP13 | U2 '16245 |
| 14 | A4 | GP12 | U2 '16245 |
| 15 | A3 | GP11 | U2 '16245 |
| 16 | A2 | GP10 | U2 '16245 |
| 17 | A1 | GP9 | U2 '16245 |
| 18 | A0 | GP8 | U2 '16245 |
| 19 | D7 | GP7 | U1 '245, DIR=GP27 |
| 20 | D6 | GP6 | U1 '245, DIR=GP27 |
| 21 | D5 | GP5 | U1 '245, DIR=GP27 |
| 22 | D4 | GP4 | U1 '245, DIR=GP27 |
| 23 | D3 | GP3 | U1 '245, DIR=GP27 |
| 24 | D2 | GP2 | U1 '245, DIR=GP27 |
| 25 | D1 | GP1 | U1 '245, DIR=GP27 |
| 26 | D0 | GP0 | U1 '245, DIR=GP27 |
| 27 | VCC | — | +5 V in, to the 3.3 V regulator |
| 28 | /MREQ | — | — not connected |
| 29 | /M1 | — | — not connected |
| 30 | /RFSH | — | — not connected |
| 31 | /IORQ | GP24 | U3 '245 |
| 32 | /RD | GP25 | U3 '245 |
| 33 | /WR | GP26 | U3 '245 |
| 34 | /HALT | — | — not connected |
| 35 | /INT | — | — not connected |
| 36 | /NMI | — | — not connected |
| 37 | /BUSRQ | — | — not connected |
| 38 | /BUSAK | — | — not connected |
| 39 | READY | — | — not connected |
| 40 | /BRST | — | — not connected |
| 41 | /RSET | GP44 | U3 '245 |
| 42 | /ROMEN | GP28 | U3 '245 |
| 43 | ROMDIS | GP29 | U3 '245, + 2k2 pull-down |
| 44 | /RAMRD | — | — not connected |
| 45 | RAMDIS | — | — not connected |
| 46 | CURSOR | — | — not connected |
| 47 | LPEN | — | — not connected |
| 48 | /EXP | — | — not connected |
| 49 | GND | — | ground |
| 50 | CLK4 | — | — not connected |

Two of those are new relative to LambdaSpeak 3, which left them unconnected
because it had no ROM emulation: **/ROMEN (42)** and **ROMDIS (43)**.

## The decode, and why there is no gate

An earlier draft of this document specified a three-input gate for
`/ROMEN AND A14 AND A15`. It is not needed, and the reason is in how the gate
array drives /ROMEN. It goes low only when

* A15 = A14 = 0 and the lower ROM is enabled, or
* A15 = A14 = 1 and the upper ROM is enabled.

So whenever /ROMEN is low, A15 and A14 already agree, and **A15 alone says
which ROM is being read**. That is a single condition, which a PIO `JMP PIN`
tests in one instruction with no scratch register and no logic on the board.
A15 is valid long before /ROMEN falls, so it is stable when sampled.

The card therefore needs no decode glue at all.

## ROMDIS

Active **high**: driving it high forces the CPC's internal ROM inactive, so
it is asserted only while this card is actually answering a read, and
released immediately afterwards. The state machine drives it from side-set on
the same instruction that turns the data pins around, so it can never be
asserted while the bus is still turning.

A **2k2 pull-down** holds it inactive when nothing drives it -- including
while the card is unpowered or the state machine is stopped, which is the
case whenever no ROM slot matches the selected number.

## Pin assignment

The RP2350B in the PGA2350 has 48 GPIO. The CPC bus takes 30 and everything
else lives from GP32 up.

| GPIO | Signal | Notes |
|---|---|---|
| GP0-GP7 | D0-D7 | 74LVC245, direction from GP27 |
| GP8-GP23 | A0-A15 | input only; **must stay consecutive** |
| GP23 | (A15) | also the ROM responder's JMP pin |
| GP24 | /IORQ | |
| GP25 | /RD | |
| GP26 | /WR | |
| GP27 | DIR | 1 = the '245 drives the CPC |
| GP28 | /ROMEN | CPC pin 42 |
| GP29 | ROMDIS | CPC pin 43, with the 2k2 pull-down |
| GP30 | UART TX | MP3 module, FTDI, or MIDI OUT |
| GP31 | UART RX | MP3 module, FTDI, or MIDI IN |
| GP32 | AUDIO | 8-bit PWM, 586 kHz carrier |
| GP33/GP34 | SDA/SCL | DS3231 clock |
| GP35-GP42 | LED0-7 | the bar that `&F0` writes to |
| GP43 | /MUTE | the amplifier's shutdown pin |
| GP44 | /RSET | CPC pin 41, so a machine reset resets the card |
| GP45-GP47 | — | spare |

Two constraints are not negotiable, because PIO depends on them. A0-A15 must
be consecutive from GP8, since one `IN` snapshots the whole address; and
D0-D7 must be consecutive from GP0, since one `OUT` drives the whole byte.

**GP16 is A8, not audio.** It is the obvious pin to reach for and it sits in
the middle of the address bus; a PWM output there fights the address buffer.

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

One PWM pin, a two-pole RC reconstruction filter, a volume control, and a
PAM8403-class amplifier module. That is the whole path, because DECtalk, the
SP0256, LambdaDrum and Amdrum are all summed digitally inside the chip --
which is what removes LambdaSpeak 3's summing op-amp and its ten-way routing
DIP switch.

```
             R1 1k           R2 4.7k         C3 1u
 GP32 ──────/\/\/\──┬───────/\/\/\──┬────────┤├────┐
 (PWM, 586 kHz)      │                │              │
                 C1 15n           C2 3.3n         ┌──┴──┐
                     │                │           │ VR1 │ 50k log
                    GND              GND          │     ├──── PAM8403 IN
                                                  └──┬──┘
                                                    GND
 GP43 ────────────────────────────────────────────────────── PAM8403 /SHUTDOWN
```

**The filter.** The PWM carrier is 586 kHz -- 150 MHz divided by the 8-bit
wrap of 256 -- and the audio is 11025 Hz sampled, so everything real is below
5.5 kHz. Two poles at about 10.5 kHz leave the audio band alone and still
bury the carrier:

| | |
|---|---|
| 1 kHz | −0.1 dB |
| 5 kHz | −1.8 dB |
| 5.5 kHz (Nyquist) | −2.1 dB |
| 586 kHz (carrier) | −70 dB |

That puts the residual carrier at roughly 520 µV at the amplifier input,
against a 1.65 V signal swing. Inaudible, and far below what a class-D
amplifier's own output filter would pass anyway.

R2 is deliberately much larger than R1 so the second stage barely loads the
first, and the 50 k pot barely loads the second. Corner frequencies chosen
so both stages land together; one pole would only reach −35 dB at the
carrier, which is not enough to be comfortable.

**The DC block.** PWM idles at mid-scale, so the filter output sits at about
1.65 V. C3 removes it. 1 µF into the 50 k pot puts the high-pass corner at
3.2 Hz, well below anything DECtalk produces. If a PAM8403 *module* is used
rather than a bare chip it has its own input capacitors; two in series simply
raise that corner a little, which is harmless.

**Volume.** A 50 kΩ logarithmic pot. Log rather than linear because the ear
is logarithmic and a linear pot puts the whole useful range in the last
quarter of its travel. Most PAM8403 modules ship with a pot already fitted
and that one can be used instead -- in which case VR1 is omitted and the
filter feeds the module directly.

**Mute.** The PAM8403's shutdown pin on GP43. Class-D amplifiers thump when
powered up or down; holding shutdown asserted until the firmware has settled
and the PWM is idling at mid-scale avoids it. Not strictly required, and one
GPIO is cheap.

**Into the CPC.** Pin 1 of the expansion connector is SOUND, which lets a
card inject audio into the machine's own output. LambdaSpeak 3 routed its
mix there through the DIP switch. Optional here, through a series resistor
and a blocking capacitor; the card has its own amplifier and speaker output,
so this is only for hearing it through the CPC.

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
| R 1k, 4.7k; C 15n, 3.3n, 1u | audio reconstruction filter |
| 50k log pot | volume, unless the amp module's own is used |
| 2k2 | ROMDIS pull-down |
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

Settled since the first draft: the pinout, ROMDIS's polarity and pull-down,
/ROMEN's behaviour, and the decode -- which turned out to need no gate.

Still open:

1. **Daisy-chaining.** Whether this card must pass the bus through to a
   second connector, which changes buffering and loading. LambdaSpeak 3 did
   not; `CPCConnector` and `LambdaBoard` exist to do it separately.
2. **Power budget.** An RP2350B at 150 MHz with DECtalk running, plus the
   amplifier, against what the expansion port's +5 V will actually give on a
   464 or 6128. This wants measuring, not estimating.
3. **Series resistors on D0–D7**, between the buffer and the connector, to
   bound the current if two drivers ever overlap.
4. **Whether the RP2350 should see /RSET at all.** Wiring CPC pin 41 to a
   GPIO lets the card notice a machine reset; wiring it to RUN would reset
   the chip outright, which would lose an in-progress sample upload. The
   GPIO is the cautious choice and is what the pin map shows.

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
