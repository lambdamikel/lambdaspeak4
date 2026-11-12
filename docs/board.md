# The board

Board 1 -- a rev 2 PCB -- is built, and has been running in a CPC 464 since 2026-10-16 -- the
bring-up order further down records what that took. Rev 3 is rev 2 plus
`D6`, `R37` and `C18`; its PCBs arrived on 2026-11-12 and none is built yet.
The tables here describe rev 3, and board 1 is rev 2 with the `ROMDIS` diode
bodged in. This began as the pin assignment and parts list the firmware
implied, written down so a schematic could follow it; the schematic exists
now, and `hardware/netlist.py` is the authority where the two differ.

There are two firmware builds: the default one for the 464, and
`-DCPC_664_6128=ON` for a 664 or 6128, whose own uPD765 answers
`&FB7E`/`&FB7F` -- that build never answers those ports or ROM 7, and leaves
the flash disc library off (`firmware/CMakeLists.txt`). Board 1 passed
everything tried on a 6128 with it on 2026-11-06; a 664 has not been tried.

## The expansion connector

50-way, MX4-compatible. Odd pins are 1..49, even 2..50, and the ordering was
taken from LambdaSpeak 3's own schematic and checked against CPCWiki's
pinout -- they agree.

**A 2×25 right-angle shrouded IDC box header, not edge fingers.** This is an
MX4 *I/O extension board*, exactly as LambdaSpeak 3 and FS are, and it
reaches the CPC one of two ways: a 50-pin ribbon cable to an edge-connector
adapter, or plugged straight into a backplane -- MotherX4, LambdaBoard, or
MegaLambda x6.

Of the 50, 35 are connected: 32 signals, +5 V and two grounds. Everything to
do with bus mastering, interrupts, refresh and the light pen is left alone.

| Pin | Signal | RP2350 | Through |
|---:|---|---|---|
| 1 | SOUND | — | optional: card audio into the CPC's output |
| 2 | GND | — | ground |
| 3 | A15 | GP23 | U2/U3 74LVC245 |
| 4 | A14 | GP22 | U2/U3 74LVC245 |
| 5 | A13 | GP21 | U2/U3 74LVC245 |
| 6 | A12 | GP20 | U2/U3 74LVC245 |
| 7 | A11 | GP19 | U2/U3 74LVC245 |
| 8 | A10 | GP18 | U2/U3 74LVC245 |
| 9 | A9 | GP17 | U2/U3 74LVC245 |
| 10 | A8 | GP16 | U2/U3 74LVC245 |
| 11 | A7 | GP15 | U2/U3 74LVC245 |
| 12 | A6 | GP14 | U2/U3 74LVC245 |
| 13 | A5 | GP13 | U2/U3 74LVC245 |
| 14 | A4 | GP12 | U2/U3 74LVC245 |
| 15 | A3 | GP11 | U2/U3 74LVC245 |
| 16 | A2 | GP10 | U2/U3 74LVC245 |
| 17 | A1 | GP9 | U2/U3 74LVC245 |
| 18 | A0 | GP8 | U2/U3 74LVC245 |
| 19 | D7 | GP7 | `R34` 100 Ω, U1 74LVC245, DIR=GP27 |
| 20 | D6 | GP6 | `R33` 100 Ω, U1 74LVC245, DIR=GP27 |
| 21 | D5 | GP5 | `R32` 100 Ω, U1 74LVC245, DIR=GP27 |
| 22 | D4 | GP4 | `R31` 100 Ω, U1 74LVC245, DIR=GP27 |
| 23 | D3 | GP3 | `R30` 100 Ω, U1 74LVC245, DIR=GP27 |
| 24 | D2 | GP2 | `R29` 100 Ω, U1 74LVC245, DIR=GP27 |
| 25 | D1 | GP1 | `R28` 100 Ω, U1 74LVC245, DIR=GP27 |
| 26 | D0 | GP0 | `R27` 100 Ω, U1 74LVC245, DIR=GP27 |
| 27 | VCC | — | +5 V in, to the 3.3 V regulator |
| 28 | /MREQ | — | — not connected |
| 29 | /M1 | — | — not connected |
| 30 | /RFSH | — | — not connected |
| 31 | /IORQ | GP24 | U4 74LVC245 |
| 32 | /RD | GP25 | U4 74LVC245 |
| 33 | /WR | GP26 | U4 74LVC245 |
| 34 | /HALT | — | — not connected |
| 35 | /INT | — | — not connected |
| 36 | /NMI | — | — not connected |
| 37 | /BUSRQ | — | — not connected |
| 38 | /BUSAK | — | — not connected |
| 39 | READY | — | — not connected |
| 40 | /BRST | — | `SW3`, CPC reset button |
| 41 | /RSET | GP46 | U4 74LVC245 |
| 42 | /ROMEN | GP28 | U4 74LVC245 |
| 43 | ROMDIS | GP29 | U5 74LVC32, then `D6` (rev 3; bodged on board 1); `R3` 2k2 pull-down |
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
the first instruction of `upper`, straight after `jmp pin` has established an
upper-ROM read, and releases it with `DIR` at the end. (Until 2026-10-18 it
was side-set on the `out pindirs` that turns the data pins round, which left
the machine's own ROM enabled at the start of every cycle -- see
`rom_emu.pio`.)

One gate of U5, the 74LVC32 that Perfect Paul II also carries, buffers it
from the GPIO. `U5` runs from +3.3 V, so the line is driven to 3.3 V --
about 3.05 V through `D6` -- which the CPC's 2.0 V V_IH takes comfortably. A **2k2 pull-down**, `R3`, holds it
inactive whenever `U5` is not asserting it -- on rev 3 `D6` blocks `U5`'s
low, so that is all the time the responder is not answering an upper-ROM
read -- and while the card is unpowered.

The first draft noted that a second ROM card sharing the machine could fight
a push-pull driver, and that driving ROMDIS through something that only ever
pulls high would or-together instead -- but did not design it in, because
stacking two ROM cards seemed unusual and it cost a part. Rev 3 does: `D6`,
below.

### It happened, on 2026-10-16

**A DDI-3 with Parados is that second ROM card.** With this card plugged
into the same machine its ROM vanished entirely: the 464 booted to BASIC
with cassette only and no Parados banner, and pulling this card out brought
it straight back.

`U5` is push-pull. It does not release `ROMDIS`, it holds it **low**
continuously for as long as the card is powered, so the DDI-3 could never
assert it and its ROM was never enabled. `R3` cannot help -- a 2k2 pull-down
loses to a totem-pole output every time.

It cost most of an evening because every plausible software cause had to be
eliminated first, and each elimination was clean and each was wrong:

* `ROMDIS` measured 0 V at `U5` pin 3, which looked like the card keeping
  out of the way. It was the card **holding the line down**. The same
  reading means both things and nothing distinguishes them from one side.
* `rom_hw_init` makes GP29 a PIO output before the state machine runs, which
  looked like the obvious suspect. Compiling the ROM emulation out entirely
  (`-DNO_ROM_EMU=ON`) changed nothing.
* The RP2350 brings its pads up with the pull-down on, so `U1`'s DIR is low
  until `cpc_bus_init` runs, and the CPC scans its ROMs during exactly that
  window. Resetting the CPC alone, with the card long since booted, changed
  nothing.
* Flashing `firmware/smoke/`, which drives GP27 high and touches no other
  bus pin and runs no PIO at all, changed nothing. That is what proved it
  was not firmware: the card was inert and the ROM was still gone.

**The fix is one diode.** Cut the track at `U5` pin 3 and bridge the cut
with a Schottky, **anode on `U5`, cathode toward `ROMDIS`**. `U5` can then
pull the line high and never low, `R3` provides the idle state, and the two
cards or-together as this section always said they should. A 1N5817 drops
about 0.25 V at the 1.4 mA `R3` draws, leaving ~3.05 V against the CPC's
2.0 V V_IH.

Cutting the track alone, with no diode, is a complete fix for any machine
where this card does not need to supply a ROM -- which is every machine
until step 7 works. (Step 7 passed on 2026-10-18, and the diode below is what
lets the card supply ROMs and share the line.)

**Done on the first board, and Parados came straight back.** `J1` pin 43 is
a plated through-hole, so both layers meet at the pin: the front trace runs
on to `R3`, the back trace went to `U5`. Cutting the **back** trace alone
disconnects `U5` and leaves `R3` tied to the pin, which is the whole fix.

Two checks afterwards, board unpowered: `U5` pin 3 to `J1` pin 43 reads
**open**, and `J1` pin 43 to ground reads **2k2** -- the second one being
what proves ROMDIS is still held low at the connector rather than floating.

Worth knowing for anyone doing it: `ROMDIS` has exactly one via, beside
`U5` pin 3. The via near `U3` is `GP29`, `U5`'s **input**, and cutting that
instead would leave the input floating -- a 74LVC input that settles high
would drive ROMDIS high and disable every ROM in the machine, internal one
included. Strictly worse than the fault being fixed.

**The diode is in, and it works.** Fitted on the first board the same
evening, bridging the cut: a 1N5817 with its anode on the `U5` side and the
band toward `J1` pin 43. Parados still announces itself on boot, which is
the test that matters -- it proves the diode blocks while `U5` idles, so
the DDI-3 can assert `ROMDIS` freely. And our own responder can now assert
it too, which the bare cut did not allow.

Use a **Schottky**, not a signal diode. The drop comes straight off the
asserted level: a 1N5817 leaves about 3.05 V against the CPC's 2.0 V
V_IH, where a 1N4148 leaves 2.70 V. The silicon part would work, but for
an identical part already on the board there is no reason to halve the
margin. They are easy to confuse and a meter separates them instantly --
0.15-0.35 V on diode test is the Schottky, 0.55-0.70 V the 1N4148.

So this board now does something the design did not: **two ROM cards share
the machine.**

**Rev 3 has it:** `D6`, a 1N5817, anode on `U5` pin 3 (net `ROMDIS_DRV`),
cathode on `ROMDIS_OUT`. With `R37`, the 10 kΩ pull-up on `U1` pin 1, these
are the two changes the first board proved it needed.

## Pin assignment

The RP2350B has 48 GPIO. The CPC bus takes GP0-GP29, thirty of them, and
/RSET on GP46; the UART is GP30/GP31, and everything else lives from GP32 up.

| GPIO | Signal | Notes |
|---|---|---|
| GP0-GP7 | D0-D7 | 74LVC245, direction from GP27 |
| GP8-GP23 | A0-A15 | input only; **must stay consecutive** |
| GP23 | (A15) | also the ROM responder's JMP pin |
| GP24 | /IORQ | |
| GP25 | /RD | |
| GP26 | /WR | |
| GP27 | DIR | **1 = the CPC drives us, 0 = we drive the CPC** — reads backwards, see Level shifting |
| GP28 | /ROMEN | CPC pin 42 |
| GP29 | ROMDIS | CPC pin 43, with the 2k2 pull-down |
| GP30 | UART TX | MP3 module (`J4`), FTDI (`J2`), or MIDI OUT |
| GP31 | UART RX | MP3 module via `R21`/`R22`, FTDI, or MIDI IN |
| GP32 | AUDIO | 8-bit PWM, 586 kHz carrier |
| GP33/GP34 | SDA/SCL | DS3231 clock, on `J3` and `J5`. **Bit-banged, not the I²C blocks** — see below |
| GP35-GP44 | LED0-9 | the ten-segment bar; with the bar pulled, socket pins 3-10 (GP37-GP44) are the `&C4` 8-bit port, bits 7 6 5 0 1 2 3 4 — see `leds.md`. **GP39 also drives the Core2350B's own LED** — see below |
| GP45 | activity LEDs | `D4` READ and `D5` WRITE, both on this one pin — see `leds.md` |
| GP46 | /RSET | CPC pin 41, so a machine reset reaches the card as a signal |
| GP47 | PSRAM CS | **not on the carrier.** The module's PSRAM chip select, enabled at boot and holding the drive's disc. Not linked to `BOOTSEL` — see below |
| — | RUN | `SW1`, the card's own reset — a module pin, not a GPIO |

### Choosing the module

**Settled: the Core2350B.** One is soldered into board 1, `gen_core2350b.py` holds
its pad map and generates the symbol and the footprint from it. The
comparison below is why, and is worth keeping in case it ever has to be
made again -- the two are **not** footprint-compatible.

| | Pimoroni PGA2350 (PIM722) | Waveshare Core2350B |
|---|---|---|
| chip | RP2350B | RP2350B |
| GPIO | 48 | 48 |
| flash | 16 MB | 16 MB (`W25Q128JVSIQ`) |
| PSRAM | 8 MB | 0, 2 or 8 MB by variant |
| pins | 64, two concentric rings, 25.4 mm square | 64, **two concentric rings, 25.4 mm square — the same form** |
| USB | on the module | `USBD_N`/`USBD_P` on the header, or an FPC adapter |
| where | DigiKey, Farnell, Pi Hut, Pimoroni | Amazon, Waveshare |

Neither is better across the board:

* The two are **physically much alike**: both are 25.4 mm squares with a
  two-ring perimeter of pads at 2.54 mm pitch, outer ring spanning 22.86 mm
  and inner 17.78 mm, pad centre to pad centre. The Core2350B schematic's "four 8×2 headers" P1–P4 are
  one per edge, not four separate connectors -- an earlier draft of this
  document said otherwise and was wrong. **Their pin orders differ, so the
  footprints are still not interchangeable**, but the mechanical work is the
  same either way.
* **Board 1 has the 8 MB variant**, measured on 2026-10-30 rather than
  assumed: the console's `M` command puts GP47 into its QMI CS1 function and
  sends read-ID, and the chip answers KGD `0x5D`, EID `0x53` — an
  APS6404-compatible 64 Mbit die, 8 MB. (The marking is `EMI7016MSMI`, which
  is in no distributor's catalogue and whose "7016" means nothing useful; the
  die identifies itself correctly regardless.) (Since 2026-11-03 PSRAM is
  enabled at boot and `M` only reports what that init found -- the size, the
  read-ID bytes and the disc in the drive.) An earlier draft of this
  document said to take the 0 MB variant, "since this design keeps everything
  in flash and never touches PSRAM" — true when it was written, and wrong for
  what comes next.
* **Disc emulation is why that matters.** A mounted disc image in PSRAM has no
  wear limit and no erase stall, where flash has both — and a standard 180 KB
  CPC image is ~184 KB, so 8 MB holds forty of them. Specify **8 MB** for any
  further board. (As built, PSRAM holds only the drive's disc -- 1 MB -- and a
  1 MB staging area for uploads into flash; the library is 54 flash slots of
  256 KB. See `disc-emulation.md`.)
* It also brings `USBD_N` and `USBD_P` out on the header, so USB can go on
  the carrier board -- useful, because the firmware's console is on USB and
  that is how bring-up steps 1 and 2 are checked. Here that is `J10`, a plain
  1 x 5 header: **the receptacle itself is not on the card**, it arrives on a
  breakout. See Programming.
* The **PGA2350 is the better-distributed part** and has USB on the module
  itself.

**GP47 is caveated on both, for different reasons.** On the PGA2350 it is
the PSRAM chip select, joined by a cuttable trace. On the Core2350B this
document used to say it was tied to `BOOTSEL` through `R11`, a 0 Ω link,
from a reading of Waveshare's schematic. The module says otherwise: its
`BOOTSEL` and `GP47` pads are not linked, measured on a spare 8 MB module on 2026-11-12: 0.69 MΩ between the two pads.
On the PSRAM variants GP47 is simply the PSRAM's chip select. This design needs only GP45, which
is free on both. (Since 2026-11-03 it uses GP47 too, for what the module wires
it to: the PSRAM's chip select.)

### Mapping the GPIO numbers to the Core2350B

Everything in this document names **GPIO numbers** -- GP0, GP8 and so on --
because those belong to the RP2350B and are the same whichever module
carries it. What differs is which physical pin each one appears on.

**Both modules are physically the same shape**, which an earlier draft of
this document got wrong. The Core2350B's schematic draws its 64 pins as four
`Header 8X2` symbols, `P1`–`P4`, and that reads like four separate
connectors -- but Waveshare's dimension drawing shows they are the four
*sides* of a square ring, exactly as the PGA2350 is described. Each side is
sixteen pins in two rows, which is why the schematic splits them that way.

| | |
|---|---|
| board | 25.40 × 25.40 mm |
| pin field | 22.86 × 22.86 mm |
| pitch | 2.54 mm |
| outer ring | 10 positions a side, on 22.86 mm — 36 pads |
| inner ring | 8 positions a side, on 17.78 mm — 28 pads |

Not PLCC, which is 1.27 mm — half this pitch.

So the pad pattern very likely serves both modules; the pin order does not,
so a board is still laid out for one or the other. Worth checking the PGA2350's own drawing before relying
on it, but the pad pattern above is measured from Waveshare's.

For the Core2350B, **read off a physical board** -- pad 1 at the top-left
corner, then clockwise round the outer ring and clockwise round the inner
one. `hardware/gen_core2350b.py` holds that map and checks it three ways:
64 pads, GPIO 0-47 present exactly once each, six grounds. It generates both
the symbol and the footprint, so the schematic cannot drift from it.

| signal | GPIO | Core2350B pad |
|---|---|---|
| D0-D7 | GP0-GP7 | 2, 37, 36, 64, 35, 63, 34, 62 |
| A0-A15 | GP8-GP23 | 33, 61, 32, 60, 31, 59, 30, 29, 58, 27, 57, 26, 56, 25, 55, 24 |
| /IORQ | GP24 | 54 |
| /RD | GP25 | 23 |
| /WR | GP26 | 53 |
| DIR | GP27 | 22 |
| /ROMEN | GP28 | 52 |
| ROMDIS | GP29 | 21 |
| UART TX | GP30 | 20 |
| UART RX | GP31 | 51 |
| AUDIO PWM | GP32 | 18 |
| I2C SDA | GP33 | 50 |
| I2C SCL | GP34 | 17 |
| LED0-LED9 | GP35-GP44 | 49, 16, 48, 15, 47, 14, 46, 13, 45, 12 |
| activity LEDs `D4`/`D5` | GP45 | 11 |
| /RSET | GP46 | 44 |

and the pads that are not GPIO:

| | pad |
|---|---|
| `VBUS` | 3 |
| `+3V3` | 38 |
| `3V3_EN` | 4 |
| `RUN` | 5 |
| `BOOTSEL` | 8 |
| `USB_DP` / `USB_DM` | 6 / 7 |
| `SWDIO` / `SWCLK` | 43 / 41 |
| `ADC_VREF` | 40 |
| GND | 1, 10, 19, 28, 39, 42 |

**GP47 is pad 9 and is not on the carrier** -- it is the module's PSRAM chip
select; see below.

**This replaces an earlier table written in terms of `P1`-`P4`**, the four
`Header 8X2` symbols on Waveshare's schematic. Those are the four sides of
the ring rather than four connectors, and the numbering in that table came
from a schematic rendering the document itself said was not clear enough to
trust. A map read off the board supersedes it.

**47 of the 48 are used by the carrier** -- every GPIO except GP47, which it
cannot drive at all and the module uses as its PSRAM chip select -- which is
why the part is not negotiable either.
The CPC bus alone takes 30 -- sixteen address, eight data, /IORQ, /RD, /WR,
DIR, /ROMEN and ROMDIS -- and audio, UART, I2C, the ten-segment bar, the
activity LEDs on GP45 and /RSET take the other seventeen. An RP2350**A** has 30 GPIO in total, so the
bus would consume every one and leave nothing for anything else.

GP47 is not really spare, on either module and for overlapping reasons. On
the PGA2350 it is the PSRAM chip select, joined by a cuttable trace. On the
Core2350B's 2 MB and 8 MB variants it is the PSRAM chip select. (This used
to add a 0 Ω `R11` link to `BOOTSEL`; there is none -- see above.)

That is not a coincidence: `QMI CS1n` is only available on **GP0, GP8, GP19
and GP47**, and the first three are prime low-numbered pins that any module
designer would keep free. GP47 is the one that gets used.

It matters even though this design never enables PSRAM. An unconfigured
chip select floats, and a PSRAM that selects itself at random will drive the
shared QSPI data lines and fight the flash. So `main()` drives **GP47 high**
at start-up and leaves it there -- deselected for good. That is harmless on
a module without PSRAM, and would have been harmless on `BOOTSEL` too,
which is only sampled during boot and wants to be high anyway.

(Superseded 2026-11-03: PSRAM is enabled now, for the drive's disc. The SDK's
runtime init gives GP47 to the QMI as CS1 before `main()` runs -- named at
build time, `PICO_PSRAM_CS_PIN=47` in `firmware/CMakeLists.txt`, so the CS
search never probes GP0 or GP8, which are D0 and A0 here -- and `main()`
leaves the pin alone.)

**GP45 was the one genuinely free GPIO.** It went to the DS3231's `SQW`,
came back when `J5` dropped to four pins, and now drives both port-activity
LEDs — `D4` and `D5` share it, which is the whole reason that circuit is a
three-state trick rather than two pins. **Nothing is left spare**, which is
the answer to any future "could we just add one more pin".

Two constraints are not negotiable, because PIO depends on them. A0-A15 must
be consecutive from GP8, since one `IN` snapshots the whole address; and
D0-D7 must be consecutive from GP0, since one `OUT` drives the whole byte.

**GP16 is A8, not audio.** It is the obvious pin to reach for and it sits in
the middle of the address bus; a PWM output there fights the address buffer.

## Level shifting

The CPC bus is 5 V and the RP2350 is not 5 V tolerant, so every line from the
edge connector goes through a buffer. Same part throughout, and the same one
Perfect Paul II uses: **74LVC245 in SOIC-20**.

74LVC has no clamp diode to VCC, so a 3.3 V-powered 74LVC input tolerates a
5 V swing -- the manufacturer-supported case, not a trick. 74HC or 74LV would
not do, because their input clamps would conduct the CPC's +5 V into the
3.3 V rail.

**`R27`–`R34`, 100 Ω, sit between `U1`'s A side and the connector**, and
only there. `U1` is the one buffer that ever drives the CPC, so it is the
one that can meet another driver. Two things make that possible: a brief
overlap inside the PIO, about 13 ns -- two PIO cycles at 150 MHz -- while
the buffer is already enabled towards the CPC and the chip's pins are still
inputs; and any future mis-decode. 100 Ω bounds a 5 V contention to 50 mA, which the '245 survives
indefinitely, and against the bus's ~100 pF it costs 10 ns of edge -- one
percent of a 1 µs CPC cycle, and the Z80 samples nowhere near that
boundary. 33 Ω would be the choice if edge speed mattered here. It does
not.

| | |
|---|---|
| U1 | D0-D7, DIR = GP27 — the only bidirectional one, and the only one with series resistors |
| U2, U3 | A0-A15, DIR tied, CPC to chip |
| U4 | /IORQ, /RD, /WR, /ROMEN, /RSET — five of eight |
| U5 | 74LVC32 — one gate buffers ROMDIS out |

### `U1`'s direction reads backwards, and `CE` is tied low

**GP27 high is the CPC driving us. GP27 low is us driving the CPC.** That is
the opposite of what the net name suggests and of what this document said
until 2026-10-16, so it is set out here with the evidence.

`U1`'s **A side faces the connector**: pins 2-9 are `D0_BUF`-`D7_BUF`,
through `R27`-`R34` to `J1`. Its **B side is GP0-GP7**, pins 11-18. A
74LVC245 sends **A to B when DIR is high**, and the KiCad symbol names pin 1
`A->B` for exactly that reason. So high means data flowing from the
connector into the chip.

Two things make getting this wrong expensive rather than merely incorrect:

* **`U1` pin 19, `CE`, is tied to ground.** The buffer is permanently
  enabled. There is no output-disable to fall back on, and no third state:
  one of the two directions is always being driven.
* **The RP2350 brings its pads out of reset with the pull-DOWN enabled**
  (`PADS_BANK0_GPIO0_PDE_RESET` is 1). So a firmware that does not touch
  GP27 at all leaves DIR low, which is the card driving the Z80's data bus,
  from power-on until something says otherwise.

`cpc_bus.pio` had the two `set pins` values the wrong way round, and
`firmware/smoke/` did not drive GP27 at all. Both are fixed: the PIO drives
DIR low only for the few hundred nanoseconds it is actually answering a
read, and both firmwares now drive GP27 high at start-up, pull it up, and
pre-load the PIO state machine's pin value so the pad never dips low as the
SM takes it over.

**The symptom, for anyone who meets it: the grey screen of death.** A 464
with this card installed and DIR stuck low never reaches BASIC, because the
Z80 is reading its own ROM through a data bus the card is holding low. It
looks like a dead machine or a bad solder joint. With DIR driven high the
same machine boots to the usual blue screen with nothing else changed.

Caught on the bench by measuring `U1` pin 1 against pin 10: it read 0 V. Nothing would have been
damaged -- `R27`-`R34` bound the contention to about 50 mA a line, which a
'245 survives indefinitely -- but the machine would not have booted, and
the fault presents as bad soldering.

**A 10 kΩ pull-up from `U1` pin 1 to pin 20 would close the remaining
window.** Firmware cannot run before the boot ROM has loaded it, and for
those few tens of milliseconds the internal pull-down still rules. The two
pins are directly opposite each other at the top of the package, so it is a
tack-on across the chip rather than a redesign, and rev 3 builds it in
as `R37`.

### The 3.3 V data bus

This is the one electrical assumption on the card, so it is worth setting
out rather than alluding to.

**The card drives the CPC's data bus.** Every status read, every getter
value, every ROM byte comes out of `U1` and has to be read by the Z80. `U1`
runs from 3.3 V, so a logic high leaves the card at about 3.3 V, and the
question is whether the Z80 counts that as a one.

| | V_IH minimum | 3.3 V is |
|---|---|---|
| NMOS Z80A — what a CPC shipped with | 2.0 V | comfortable |
| CMOS Z84C00 — a common repair part | 0.7 × VCC = **3.5 V** | **below spec** |

So on an original machine there is no question at all, and on one that has
had a CMOS Z80 fitted, 3.3 V is nominally too low.

**In practice it works, and on better evidence than a datasheet threshold.**
BluePillCPC drives this same bus from an STM32F103 at 3.3 V and the CPC reads
it without complaint, and `mattcallow/CPC_PICOROM` does the same from a Pico
with no translator at all. Perfect Paul II does not settle it either way,
because that card only ever *listens* to the Apple bus.

So the card is built at 3.3 V, and **that decision is settled** -- there is
no dual-supply translator on the board and no footprint for one.

An earlier draft laid a second, unpopulated SOIC-24 footprint beside `U1`
for a `74LVC4245A`, wired to the same nets, as an escape hatch for a machine
with a CMOS Z80 that read unreliably. That part is gone from the design. It
is recorded here because the reasoning still matters if the failure ever
turns up, and because the '4245A has a trap that would cost a day, and a
second that turned out not to be one:

* **The A side is the 5 V side.** `VCC(A)` is documented as "supply voltage
  (5 V bus)" and `VCC(B)` as "(3 V bus)" -- the opposite of what the
  lettering suggests. Its B pins also run backwards relative to A.
* **`DIR` is not inverted relative to the '245.** On a 74LVC245, `DIR`
  high sends A to B, and `U1`'s A side faces the connector, which is why
  GP27 high means "the CPC drives us". The '4245A's function table is the
  same -- `DIR` low is B to A, high is A to B (TI SN74LVC4245A, table 7-1)
  -- and its A side, the 5 V one, would face the connector too, so the
  firmware's `DIR` sense would carry over unchanged. (Corrected 2026-11-05:
  this used to say GP27 high drove the CPC and that a '4245A flipped the
  sense -- both the backwards reading in *`U1`'s direction reads
  backwards*.)

The realistic remedy for such a machine is its own small adapter, or fitting
an NMOS Z80, rather than carrying dead pads on every board built.

## Audio

No amplifier. Perfect Paul II needs one because an Apple II has nowhere to
send audio; a CPC has the SOUND pin on the expansion connector and the user
has speakers. So the card offers a **line out** and a route **into the CPC's
own audio**, and lets whatever is downstream do the amplifying. That removes
the PAM8403, its draw from the CPC's +5 V, the speaker header and the mute
GPIO.

```
Filter, and the buffer that feeds both destinations
---------------------------------------------------

    GP32 ──[R1 1k]──┬──[R2 1k]──┬────● F
    (PWM)           │           │
               [C1 10n]    [C2 10n]
                    │           │
                   GND       [SW2.2]
                                │
                               GND

    F ●──── U6 pin 3 (+A)                   [LK1] across F and pin 1
            U6 pin 1 (outA) ──┬──[C3 10u]──● OUT
            U6 pin 2 (-A)  ───┘

    F ●──── U6 pin 5 (+B)                   [LK2] across F and pin 7
            U6 pin 7 (outB) ──┬─────────────● INJ
            U6 pin 6 (-B)  ───┘

Line out -- the card in mono on both channels, the MP3 in stereo
----------------------------------------------------------------

                         RV1 20k, as a divider
                       ┌─────────────────┐
         OUT ●──── 1 ──┤                 ├── 3 ──── GND
                       │        2        │
                       └────────┬────────┘
                                │ wiper
                 ┌──────────────┘
                 ├──[R16 10k]────────────┬── J9 tip
                 └──[R17 10k]───────────┬┼── J9 ring
                                        ││   J9 sleeve ──── GND
                J8 ring (R) ──[R26 10k]─┘│
                J8 tip  (L) ──[R25 10k]──┘

Into the CPC -- mono, both sources, each on its own path
--------------------------------------------------------

   INJ ●──[SW2.1]──[R18 4k7]──[RV2 10k]──[C15 2u2]──┐
                                                    │
   J8 tip  (L) ──[R23 22k]──┐                       │
   J8 ring (R) ──[R24 22k]──┴─[SW2.3]─[C17 2u2]─────┤
   J8 sleeve   ──── GND                             │
                                CPC pin 1 (SOUND) ──●
```

**`RV1` is a three-terminal divider**, not a variable resistor: pin 1 to the
filter output, pin 3 to ground, and the wiper on pin 2 carries the signal.
Wiring it as a two-terminal rheostat instead would leave the output floating
at one end of travel and make the level depend on whatever is loading it.

**`RV2` is the opposite -- a rheostat**, because what it sets is how much
current is injected into a summing node, and that is a series resistance.
Tie its wiper to one end so a lost wiper contact fails to the full 10 kΩ
rather than to an open circuit. With `R18` it spans 4.7–14.7 kΩ.

| net | from | to |
|---|---|---|
| PWM | `A1` GP32 | `R1` |
| — | `R1` | `R2`, `C1` |
| — | `C1` | GND |
| F | `R2` | `C2`, `U6` pins 3 and 5, `LK1` pin 1, `LK2` pin 1 |
| — | `C2` | `SW2.2` |
| — | `SW2.2` | GND |
| OUT-A | `U6` pins 1 and 2, `LK1` pin 2 | `C3` |
| INJ | `U6` pins 6 and 7, `LK2` pin 2 | `SW2.1` |
| — | `U6` pin 8 | +3.3 V, with `C13` 100 nF to GND |
| — | `U6` pin 4 | GND |
| OUT | `C3` (+ toward the filter) | `RV1` pin 1 |
| — | `RV1` pin 3 | GND |
| LEVEL | `RV1` pin 2, wiper | `R16`, `R17` |
| — | `R16` | `J9` tip |
| — | `R17` | `J9` ring |
| — | `J9` sleeve | GND |
| — | `SW2.1` | `R18` |
| — | `R18` | `RV2` pins 1+2 |
| — | `RV2` pin 3 | `C15` |
| SOUND | `C15`, non-polarised | `J1` pin 1 |
| — | `J8` tip, ring | `R23`, `R24` |
| — | `J8` sleeve | GND |
| — | `R23`, `R24` | `SW2.3`, pin 3 |
| — | `SW2.3`, pin 4 | `C17` |
| SOUND | `C17`, non-polarised | `J1` pin 1 |

**`SW2`, a 3-way DIP.**

| | pins | |
|---|---|---|
| `SW2.1` | 1 & 6 | the card's own audio into the CPC, connector pin 1 |
| `SW2.2` | 2 & 5 | filter: closed is two poles, open is one |
| `SW2.3` | 3 & 4 | the MP3 module's audio into the CPC |

**A DIP switch's poles are numbered around the package, not down one
side** — on a 3-way they are pins 1&6, 2&5 and 3&4. An earlier version of
this design wired 1&2 as one pole and 3&4 as the other, which would have
put the first switch straight across the buffer output to ground. Worth
checking on any switch with more than one pole.

**Confirmed on the board on 2026-10-16**, with `U6` out of its socket and
the card unpowered: `U6` pin 7 never reaches ground in any switch
combination, each of the three switches makes only its own net, and no
switch changes another's reading. The corrected pairing is what got
fabricated.

### Injecting into SOUND

Pin 1 is documented as an *output* -- it is the AY tap -- but it is a
passive summing node and expansion cards inject there routinely. Both of the
earlier boards touch this net through **10 kΩ**: LambdaSpeak 3 in its
routing matrix, and LambdaSpeak FS as `R3`/`R4` in its bill of materials.
10 kΩ is therefore the known-good order of magnitude.

**A trimmer here is a good idea, with one precaution.** Wired as a plain
rheostat it can reach 0 Ω, and at that end the card drives the full 3.3 Vpp
straight into the node -- which is the one way to make this unpleasant, or
to load the AY. So the adjustment sits **behind a fixed minimum**: `R18` at
4.7 kΩ in series with `RV2`, a 10 kΩ trimmer. The range is 4.7 kΩ to
14.7 kΩ, it brackets the 10 kΩ both earlier boards use, and it cannot be
turned into a short however enthusiastically it is adjusted.

### Hearing the MP3 module without an amplifier

The YX5300 board brings its audio out on a **headphone jack and nothing
else** -- there is no audio on its four-pin header. So `J8` is a 3.5 mm
socket on the card, a short jack-to-jack lead joins the two, and the card
sums the two channels into the CPC's SOUND pin. The CPC does the
amplifying, as it does for everything else.

**Summing is two resistors, because SOUND is mono and a passive summing
node is what it already is.** 22 kΩ each: for correlated material the pair
is 11 kΩ, the same order as the 10 kΩ both earlier boards inject through.
Cross-loading between the module's two channels through 44 kΩ is nothing to
a headphone driver.

**There is no trimmer, deliberately.** The YX5300 takes a 30-step volume
command over the same UART the card is already driving, so the level is
already adjustable from the CPC at runtime. A trimmer would duplicate a
control that is better where it is.

**`SW2.3` takes the route out.** It was a link, `LK3`, until the switch
grew a third pole: opening it leaves SOUND with only what `SW2.1` sends.
Putting it on the switch rather than a jumper is right because it is a
listening decision, not a build one — you would genuinely flip it.

`LK1` and `LK2` stay links, because they are not independent of `U6`: the
rule is fit the links **or** fit the chip, and you can only sensibly change
them with `U6` out of its socket. A switch would buy nothing and would put
a "never both" condition on a user-facing control.

### The same audio on the line out, so one amplifier can stay plugged in

The module's audio reaches `J9` as well, by a second pair of resistors, and
**in stereo** -- `R25` takes L to the tip and `R26` takes R to the ring,
rather than summing first as the CPC path has to. The card's own audio is
mono and sits on both.

**`R16` and `R17` go from 100 Ω to 10 kΩ to make this work**, and that is
the one real cost. At 100 Ω the jack is driven straight from `RV1`'s wiper,
which at either end of travel is very nearly zero ohms -- 10 kΩ of MP3
summed against that would be inaudible. At 10 kΩ each, `J9` becomes a
genuine passive summing node with the two sources equally weighted.

| | before | after |
|---|---|---|
| line-out source impedance | `RV1` wiper + 100 Ω | ≈ 5 kΩ |
| into a 10 kΩ amplifier input | ≈ 0 dB | ≈ −6 dB |
| into a 47 kΩ input | ≈ 0 dB | ≈ −1 dB |

5 kΩ is a fine line-out impedance for an amplifier or powered speakers, and
the card has level to spare -- 3.3 Vpp before `RV1`. It is **not** enough to
drive headphones directly, which `J9` was never for. 100 pF of cable against
5 kΩ puts the corner at 318 kHz, so nothing audible is lost to the change.

`SW2.3` gates only the path into the CPC, deliberately: the line out is the
case where you want both sources, and the switch is there for when you do
not want the CPC repeating what the amplifier is already playing.

**`C15` and `C17` block DC.** The AY's output is
unipolar, so SOUND sits at a positive bias; without the blocking caps both
injection paths would drag that bias toward ground through 15–35 kΩ. `C15`
belonged to the existing path all along -- it was in this table and in no
net until the MP3 route went in beside it.

### The filter, and how light it can safely be

The earlier draft of this section argued against opening the filter up. That
was too cautious, and LambdaSpeak FS is the evidence: its bill of materials
lists `R5`, `C9` and `C10` as **jumper wires**, so the schematic's 220 Ω and
10 nF are not what gets built. What FS actually ships is the ATmega's own
output impedance into a single 68 nF -- a corner around 67 kHz against a
78 kHz carrier, which is **3.7 dB of attenuation**. FS puts roughly 3.3 V of
carrier on its output and is the board its author calls crystal clear.

The 586 kHz carrier here is seven and a half times higher than FS's, so far
less filtering buys far more rejection:

| `SW2.2` | poles | at 5 kHz | at 11 kHz | carrier on the cable |
|---|---|---:|---:|---:|
| open, sharp | one, 15.9 kHz | −0.4 dB | −1.7 dB | 90 mV |
| closed, clean | two, 15.9 kHz | −0.8 dB | −3.4 dB | 2.4 mV |
| *(LambdaSpeak FS, for scale)* | *one, 67 kHz* | — | — | *≈3300 mV* |

So even the open position is **thirty-six times cleaner than a board that
already sounds good**. Open for the sharp, Amiga-filter-off character FS is
liked for; closed when feeding hi-fi equipment or a long cable, where 90 mV
of ultrasonic is worth removing for nothing audible in return.

A complete bypass stays a build option rather than a switch -- leave `C1`
and `C2` unfitted -- but there is little reason: the mixer runs at 22050 Hz,
so nothing above 11 kHz exists in the signal, and the open position already
reaches 11 kHz down only 1.7 dB.

### The optional buffer: `U6`, and the two links

Both outputs hang off `RV1`'s wiper, which at mid-travel looks like a 5 kΩ
source. The CPC path loads it with `R18` + `RV2`, anywhere from 4.7 kΩ to
14.7 kΩ, so **adjusting the CPC injection moves the line-out level too** --
39% at one end of `RV2`, 54% at the other, about **2.9 dB**.

Two unity-gain followers remove it entirely, one per output, fed in parallel
from the filter node so neither control can load the other. `U6` is an
**MCP6002-I/P**: dual, rail-to-rail in and out, 1.8-6 V, **DIP-8**, and
about $0.27.

The same part does the same job on the Philips MC6400 vector graphics board,
buffering the output of an R-2R ladder -- a passive network with an
inconvenient source impedance, which is exactly the situation here.

```
    buffer A -- line out            buffer B -- CPC injection
    F ●──── U6 pin 3  (+)           F ●──── U6 pin 5  (+)
            U6 pin 1  (out) ● OUT           U6 pin 7  (out) ● INJ
            U6 pin 2  (-)  ─┘               U6 pin 6  (-)  ─┘

    U6 pin 8 ──── +3.3 V   with C13 100n across pins 8 and 4
    U6 pin 4 ──── GND
```

`OUT` goes on through `C3` to `RV1` and the line out; `INJ` through `SW2.1`,
`R18` and `RV2` to `C15` and the CPC. The full chain either side is in the
diagram at the top of this section — this one is just the block.

**The two links.** `LK1` shorts `F` to `U6` pin 1; `LK2` shorts `F` to `U6`
pin 7. **Fit the links or fit `U6`, never both** -- with the chip in, a link
would short its output back to the filter.

**Fit a DIP-8 socket and decide later.** That is the point of choosing the
through-hole part: this stops being a respin decision and becomes a
five-minute one.

And the unbuffered version is *better wired this way* than the current
topology, because the two paths then split at the filter node's 2 kΩ rather
than at the wiper's 5 kΩ:

| | interaction |
|---|---:|
| paths split at `RV1`'s wiper (the old arrangement) | 2.9 dB |
| **`LK1`/`LK2` fitted, `U6` empty** | **1.8 dB** |
| `U6` fitted | 0 dB |

So laying out for the buffer costs nothing and improves the board even
unpopulated.

**This block is now in the schematic.** The paths split at `F`, not at
`RV1`'s wiper, which is what removes the interaction; `SW2.1` takes buffer
B's output rather than the wiper's; and `C15` stays where it was, at the
SOUND end, because a series capacitor blocks DC wherever in the chain it
sits and that end is the one whose voltage is known.

**`C15` and `C17` are non-polarised**, and the reason is worth writing
down. Both sit in series with the CPC's SOUND pin, whose DC bias comes from
the AY — a number this design does not have. An electrolytic would need
that number to be oriented correctly. 2.2 µF into the 4.7 kΩ worst case is
a 15 Hz corner, which is more than enough, and a 2.2 µF film or X7R part is
small. The question simply stops mattering.

A **bipolar (NP) electrolytic** does the same job and is the easier part to
find at these values: a 4.7 µF NP takes the corner down to 7.2 Hz, which is
only better, and the footprint's 5.00 mm pitch takes a 2.5 mm radial can
once its leads are splayed — check it does not lean into a neighbour. Going
up in value costs nothing here, so fit whatever non-polarised part is to
hand at 2.2 µF or above.

One consequence of the restructure: **the CPC path now carries the full
filter output** rather than `RV1`'s attenuated one, so `RV2` alone sets the
injection level. That is what LambdaSpeak 3 and FS do — `R18` + `RV2` spans
4.7–14.7 kΩ around the 10 kΩ both of them inject through — and it is the
point of the exercise, since `RV1` no longer touches the CPC level at all.

**Biasing, which is why the buffers sit before the DC blocks.** At `F` the
signal is still centred on 1.65 V, the PWM's idle level, so a single 3.3 V
supply suits it. `C3` and `C15` then block the DC separately, one per
output. Buffering *after* a single DC block would need the signal re-biased
first, and two more resistors.

**This is not the op-amp LambdaSpeak 3 had.** That LM741 *summed* analogue
sources, which is what LambdaSpeak FS removed and what digital mixing
already replaced here. These are two followers with no gain in the path.

| net | from | to |
|---|---|---|
| F | `R2`, `C2` | `U6` pins 3 and 5, `LK1`, `LK2` |
| — | `U6` pin 1 | `U6` pin 2, `C3`, `LK1` |
| — | `U6` pin 7 | `U6` pin 6, `SW2.1`, `LK2` |
| — | `U6` pin 8 | +3.3 V, `C13` |
| — | `U6` pin 4 | GND, `C13` |
| LINE | `C3` | `RV1` pin 1 |
| SND_C | `RV2` pin 3 | `C15`, then SOUND |

### Levels

The filter output swings about 3.3 Vpp centred on 1.65 V. `C3` removes the
DC on the line out; `C15` and `C17` do it on the paths into the CPC. `RV1`, Perfect Paul II's 20 kΩ Piher
trimmer, sets the line-out level -- about a third of travel gives roughly
1 Vpp, consumer line level.

`R16`/`R17` feed tip and ring from the same mono signal, so a stereo plug
hears the card on both sides and a mono plug cannot short ring to sleeve.
They are also half of the summing network that puts the MP3 module's audio
on the same socket, in stereo -- see *The same audio on the line out*.

**No thump to suppress.** Without a class-D amplifier there is nothing to
mute: the PWM is initialised to mid-scale before the DMA starts, and `C3`
blocks the DC step. That is what freed GP45, which now drives the `D4`/`D5`
activity LEDs.

## A worn edge connector looks exactly like a firmware regression

Found the hard way on 2026-10-21. Amstrad's SSA-1 demo spoke and Roland in
Space would not, through three rounds of firmware changes; then Roland worked
with **nothing reflashed in between**, and the socket on the LambdaBoard is
suspected worn.

**The tell is in `d`, and it is `matched writes to our ports`.** A game that
polls for the card and gives up writes nothing, so that counter sits at
almost zero while `I/O cycles seen by the PIO` climbs into the millions. When
Roland was failing it read 17 -- all of them the SSA-1 demo's -- and when it
worked, 96. Reads failing while writes land is the signature: detection is
all reads, so the game never gets as far as handing over an allophone.

Everything else looks *right* while this is happening, which is what makes it
expensive: `status now` is the correct byte, `AND C0` is the value the SSA-1
wants, the read FIFOs are full at `tx=4`, and `polls that found a FULL fifo`
and the software queue drops are both zero. The card is answering properly
into a bus that is not carrying it.

**The pull-probe cannot settle it on a live machine.** It reported `/RD` as
FLOATING both while Roland was failing and while it was working, with opposite
pull-up and pull-down readings each time, because `/RD` toggles continuously
while the CPC runs. It is a quiet-bus instrument -- which is the state it was
in when it found `U4`'s unsoldered pins 15-18. Power the CPC down before
believing it.

**So the first question for any intermittent speech fault is not a code
question.** Reseat the card and run the same test twice. If a failing run and
a working run share a firmware image, the firmware is not the variable, and
three commits of speculation is what the alternative costs.

## MIDI, and what shares the UART

There is **one UART**, on GP30/GP31, and three things want it: the MP3
module, an FTDI cable, and MIDI. They are alternatives, not simultaneous --
which is how LambdaSpeak 3 and FS work too, and why the protocol only ever
exposes a single serial mode. Fit whichever the card is for; `J2` and the
DIN sockets are wired to the same pair.

MIDI in is the standard opto-isolated receiver, and out is two resistors:

```
MIDI in                                   MIDI out
-------                                   --------

  J6 pin 4 ──[R19 220R]──┬── OK1 pin 2      +3.3V ──[R14 220R]── J7 pin 4
                         │   (anode)
  J6 pin 5 ──────────────┼── OK1 pin 3      GP30  ──[R15 220R]── J7 pin 5
                         │   (cathode)
                      [D2 1N4148]           J7 pin 2 ──── GND
                       reverse across
                       the two

  OK1 pin 8 ──── +3.3 V       <- below the 6N137's 4.5 V, see below
  OK1 pin 7 ──── (open)       <- VE, enable
  OK1 pin 5 ──── GND
  OK1 pins 1, 4  no connection

  OK1 pin 6 ──┬──────────── GP31 (UART RX)
              │
              └──[R20 1k]── +3.3 V         <- pull-up to 3V3, not to 5 V
```

**The optocoupler runs from +3.3 V -- below the 6N137's datasheet range --
and it works.** On rev 2 (board 1, built) and rev 3 (fabricated, not yet
built), `OK1` pin 8 is on +3V3 and pin 7, the 6N137's enable, is not
connected. A 6N137 is specified
for **Vcc 4.5–5.5 V**, and an earlier version of this text put it on +5 V,
but the netlist never did -- and board 1 decodes live MIDI with it
(*Bring-up*, below; `MIDIIN.BAS` again on 2026-11-06), so the board stays
as it is. If a batch ever proved
marginal at 3.3 V, a 3.3 V-rated part with the same pinout would be the fix,
not a board change.

Its output on pin 6 is **open drain**, pulled up to +3.3 V by `R20`, which is
what makes the signal safe for GP31, which is not 5 V tolerant.

`R20` at 1 kΩ draws 3.3 mA through the output, against the 6N137's 7 mA
sink rating. Comfortable.

| net | from | to |
|---|---|---|
| — | `J6` pin 4 | `R19` |
| — | `R19` | `OK1` pin 2, `D2` cathode |
| — | `J6` pin 5 | `OK1` pin 3, `D2` anode |
| — | `OK1` pin 5 | GND |
| — | `OK1` pin 7 | not connected (the enable) |
| — | `OK1` pin 8 | **+3.3 V** (supply) |
| — | `OK1` pin 6 | `A1` GP31, `R20` |
| — | `R20` | **+3.3 V** |
| — | `J6` pin 2 | GND -- non-standard on a MIDI IN, see below |
| — | +3.3 V | `R14` |
| — | `R14` | `J7` pin 4 |
| — | `A1` GP30 | `R15` |
| — | `R15` | `J7` pin 5 |
| — | `J7` pin 2 | GND |

**A 6N137 is the better part here, not a substitute.** It switches at
10 Mbit against the 6N138's 100 kBd, so at MIDI's 31250 baud the edges are
clean rather than merely adequate. Pin 7 is its enable, active high and
enabled when left open, as it is here; the 6N138 has a base connection
there instead, and the H11L1 is a 6-pin part with a different arrangement
again. Pins 2, 3, 5, 6 and 8 happen to agree across the 6N137 and 6N138, so
a board laid out for one will take the other -- pin 7 is left open on this
board. That is also why the schematic draws `OK1` on KiCad's
`Isolator:6N138` symbol, valued `6N137` (`hardware/gen_sch.py`).

**220 Ω at 3.3 V is below the specification, and it works.** The MIDI
specification asks for a 5 mA current loop, and the loop has three 220 Ω
resistors in it -- two at the sender and one at the receiver, as `R19` is on
this card's own input. A classic 5 V sender gives (5 − 1.3) / 660 ≈ 5.6 mA;
at 3.3 V the same resistors give (3.3 − 1.3) / 660 ≈ **3 mA**. That is below
the specification's 5 mA but enough for the microKORG (*Bring-up*, step 6b).
The MMA's 2014 update for 3.3 V senders (CA-033) calls for much smaller
series resistors. (Corrected 2026-11-12: this said ≈4.8 mA, counting only
the sender's two resistors.)

**`J6` pin 2 is grounded, and the specification leaves it open.** Pin 2
carries the cable's shield, which MIDI grounds at the sending end only --
`J7`'s pin 2 to `GND` is right. A MIDI IN leaves it unconnected so that the
two devices' grounds never meet through the cable; that is half of what
`OK1` is for. Grounding it here joins the CPC's ground to the sender's
through the shield, which opens a path for a ground loop -- most likely as
hum on the line out, with a mains-earthed synth on `J6` and an amplifier on
`J9`. Board 1 has never shown it, and a CPC is not usually earthed through
its monitor's supply, so rev 2 and rev 3 keep it. Rev 3 is meant to be the
last revision; should the board ever be revised, leave `J6` pin 2
unconnected. On a built card, clipping pin 2 off the DIN socket before
soldering does the same.


## Serial, MP3 and MIDI

**One UART, shared four ways** — `J2` as a plain breakout, `J4` for the MP3
module, and the two MIDI sockets. They are not four ports: GP30 and GP31
land on all of them in parallel, so whichever is fitted is a board decision,
and the protocol exposes a single serial mode. **There is no GPIO left for a second UART.** 47 of the 48 are used, and the
48th is GP47, the module's PSRAM chip select, which the card cannot drive at
all: the QMI owns it.

MIDI in wants an optocoupler -- a 6N137, on the card's +3.3 V rail (see MIDI) -- with the
usual 220 Ω and diode; MIDI out wants two 220 Ω resistors. No breakout
board.

### The MP3 module, and why it has a header of its own

**The firmware does not know what an MP3 module is.** `&F1` serial mode is a
transparent byte pipe; the frames go out from the CPC. So the module only
has to be the chip the CPC-side software already talks to, and the wiring
only has to be electrically right.

That chip is the **YX5300**, on the board Catalex sold as *Serial MP3
Player v1.0*. Catalex parts have become hard to find, but the module is
widely cloned under other names — DORHEA and others sell the identical
board. **Same chip, same 9600 baud, same command set, so the CPC software
runs unchanged.** The Catalex manual's own frame is
`7E FF 06 CMD FB P1 P2 EF`.

**A DFPlayer Mini is not the same part.** It is the YX5200, a 16-pin module
rather than a 4-pin one, and its frame carries two checksum bytes that the
YX5300's does not: `7E FF 06 CMD FB P1 P2 CKH CKL EF`. The command codes are
the same and the checksum is widely reported to be optional, so it will
probably work — but "probably" is the CPC software's problem, not the
firmware's, and it has not been tried. The YX5300 is the part to buy.

**`J4`'s pin order is `TX RX VCC GND`, labelled from the card's side** —
LambdaSpeak 3's order, and not the one the Catalex manual implies. The
manual says "a total of four pins (GND, VCC, TX, RX)"; that is a list of
what the pins are, **not the order they are in**. The module's own
silkscreen reads **`RX TX VCC GND`**, from the module's perspective, so a
host-side header in the order above mates pin for pin — our TX against its
RX, our RX against its TX. LambdaSpeak 3 solders the module straight onto
that header on the back of the board, which is the proof it works.

Backwards, the module sits upside down; worse, `VCC` lands on `TX`.

### Four identical headers, one of them 5 V

`J2`, `J3`, `J4` and `J5` are all 1 × 4 at 2.54 mm, and `J2` and `J4` carry
the same signals in the same order — `TX`, `RX`, supply, `GND`, pin 1 first.
**Only the supply differs, and only on `J4`:**

| | | supply | RX pin |
|---|---|---|---|
| `J2` | UART breakout | **+3.3 V** | `GP31` directly |
| `J3` | I²C breakout | +3.3 V | — |
| `J4` | **MP3 module** | **+5 V** | `MP3_TX`, through `R21`/`R22` |
| `J5` | RTC module | +3.3 V | — |

This did not arise on LambdaSpeak 3, where the ATmega ran at 5 V and every
header was the same rail: swapping two was recoverable. Here it is not
symmetrical, so the value fields carry the voltage — `UART 3V3`, `I2C 3V3`,
`MP3 YX5300 5V`, `RTC DS3231 3V3` — but they are on the fab layer, not the
silkscreen. The silkscreen reads `TX RX 3V3 GND (UART)`, `SCL SDA 3V3 GND`,
`SCL SDA 3V3 GND (RTC)` and `MP3: TX RX VCC GND`: **`J4` is the one header
not marked with its voltage, and it is the +5 V one.**

`J10`, the USB header, is **1 × 5** and so cannot join this set by accident.
It carries its own reversal hazard instead, which is worse than any of
these — see Programming.

The swap that actually bites is an **FTDI cable into `J4`**. Its 3.3 V TX
would then drive the top of the `R21`/`R22` divider, so `GP31` sees about
2.0 V against the 2.31 V it needs — a link that looks dead or flaky rather
than obviously miswired, which is the worst kind to debug. Its VCC pin also
meets +5 V, and most FTDI cables source power there rather than take it.

**`J4` runs from +5 V, not +3.3 V**, and that decides the rest of the
circuit. The module's minimum is 3.2 V, which leaves nothing against a
3.3 V rail that sags, and it can draw up to 200 mA against a regulator
assumed to be rated 300 mA (see Power) that is already feeding the module, the buffers and the LED
bar. LambdaSpeak 3 fed it from +5 V for the same reasons.

Running it at +5 V makes its TX a 5 V output, and **GP31 is not 5 V
tolerant**, so it arrives through a divider instead of directly:

```
   J4 pin 2 (module TX) ──[R21 6k8]──┬── GP31
                                     │
                                  [R22 10k]
                                     │
                                    GND
```

5 × 10/16.8 = **3.0 V**. `R22` sits across GP31 permanently, which matters
only when MIDI is fitted instead: the optocoupler's 1 kΩ pull-up then gives
3.3 × 10/11 = **3.0 V** idle, against the 2.31 V the input needs.

Nothing is needed in the other direction. GP30 drives the module's RX at
3.3 V, and the manual is explicit that the **control logic interface can be
3.3 V or 5 V TTL** — the two specifications are independent of the supply.

### The clock's header

The clock is the same module LambdaSpeak 3 used and that is the reason to
keep it: the **ZS-042**, a DS3231 with an AT24C32 alongside it, sold by
HiLetgo among many others. `J5` follows its six-pin header in its own
order — `32K SQW SCL SDA VCC GND` — so it plugs in the way it is labelled.

**The I²C has to be bit-banged, and that is the board, not a preference.**
`J5` is wired SDA to GP33 and SCL to GP34. The RP2350 offers I²C on that
neighbourhood as:

| pin | function |
|---|---|
| GP32 | I2C0 SDA |
| GP33 | **I2C0 SCL** |
| GP34 | **I2C1 SDA** |
| GP35 | I2C1 SCL |

So the two roles are exactly inverted from what the card needs, and the pins
belong to different instances regardless — no assignment of SDA and SCL to
this pair can be driven by either hardware block. The two pairs that would
work are both spoken for: GP32 is AUDIO and GP35 is LED0.

This costs nothing. A DS3231 is a 100 kHz part with no timing subtleties,
and `firmware/smoke/` bit-bangs it in about 90 lines, open-drain, with
clock stretching honoured and a timeout so an absent module cannot hang.
**The firmware's own driver does the same** — `firmware/ls4_rtc_ds3231.c`
bit-bangs it — and reaching for `hardware_i2c` here will not work, and the
failure is silent: the pins simply never leave their idle state.

Found on 2026-10-16, when the clock was first brought up.

**`J5` is four pins — `SCL SDA VCC GND` — and the module gets clipped.**
The ZS-042's header is six, `32K SQW SCL SDA VCC GND`; LambdaSpeak 3 cut
the first two off and used a four-pin header for the rest, mounted on the
back of the board. Doing the same keeps that assembly, and it handed GP45
back: for a while **the one genuinely free GPIO on the card**, since GP47
cannot be used at all.

What is given up is `SQW` — an alarm line, or a hardware 1 Hz tick.
LambdaSpeak 3 never used it and neither does this firmware. If it is ever
wanted, the pin is still on the module: a six-pin header and a wire to
GP45 brings it back. (Since then GP45 drives the `D4`/`D5` activity LEDs, so
nothing is free; `SQW` stays unwired.)

**`32K` could not have been used anyway.** The only pin left for it was
GP47, and on the PSRAM variants that is the PSRAM chip select, which is
why `main()` used to drive it high, and why the QMI owns it now that PSRAM
is enabled. The DS3231's `32K` is an open-drain output with a pull-up, so
wiring it there would have selected and deselected the PSRAM 32,768 times a
second. (This paragraph used to say it would drag `BOOTSEL` low through
`R11`; the module has no such link -- see *Choosing the module*.)

Two things about this board that are not about the header:

* **Its I²C pull-ups go to VCC**, which is why `J5` pin 3 is +3.3 V and not
  +5 V. At +5 V the board would pull SDA and SCL to 5 V, into GP33 and GP34,
  which are not 5 V tolerant. The DS3231 itself runs from 2.3 V.
* **The battery.** The ZS-042 has a trickle-charging circuit for a
  rechargeable LIR2032, and fitting a plain CR2032 without disabling it is
  the well-known way to ruin the cell. Either fit an LIR2032, or remove the
  charging resistor and fit a CR2032. This is a property of the module, not
  of the card.

The AT24C32 comes along for the ride at address 0x57 — 4 KB of non-volatile
storage on a bus the card is already driving, should anything ever want it.

**Both modules mount on the back of the card, on their pin headers alone**,
which is how LambdaSpeak 3 did it. It is not elegant — a 49 mm MP3 board
cantilevered off four pins is held by solder, not by design — but it is
stable enough in practice and it costs nothing. If a build ever wants it
firmer, the Catalex board has four M2 holes and the ZS-042 two, so standoffs
are a later decision rather than a respin.

Alternatively, connect them with female-to-female leads, so a header whose silkscreen order does not match a
particular clone is an inconvenience, not a fault. **Worth a glance at your
own board's silkscreen before routing**, all the same: these clones do vary,
and it is the same trap the MIDI socket's pin order was.

## Parts

Deliberately the same parts as Perfect Paul II wherever they do the same job,
so nothing new has to be ordered for them -- minus the amplifier, which a CPC
does not need.

| Ref | Qty | Value | Footprint | Function |
|---|---:|---|---|---|
| `A1` | 1 | **RP2350B module** — see Choosing the module | 64 pins, 2.54 mm | RP2350**B**, 16 MB flash, the **8 MB PSRAM** variant; 47 of the 48 GPIO used |
| `U1` | 1 | `74LVC245` | SOIC-20 | data bus, DIR = GP27 |
| `U2`,`U3` | 2 | `74LVC245` | SOIC-20 | A0-A15 |
| `U4` | 1 | `74LVC245` | SOIC-20 | /IORQ, /RD, /WR, /ROMEN, /RSET |
| `U5` | 1 | `74LVC32` | SOIC-14 | ROMDIS buffer |
| `U6` | 1 | `MCP6002-I/P` | `DIP-8_W7.62mm_Socket` | the two output buffers — see Audio. `LK1`/`LK2` bypass it |
| `D1` | 1 | `1N5817` | DO-41 | CPC +5 V into the card's rail |
| `D2` | 1 | `1N4148` | DO-35 | across `OK1`'s LED, reverse protection |
| `D6` | 1 | `1N5817` | DO-41 | **rev 3:** on `ROMDIS`, so the card shares the line with other ROM boards |
| `R1`,`R2` | 2 | 1 kΩ | axial | PWM low-pass, series |
| `R3` | 1 | 2.2 kΩ | axial | ROMDIS pull-down |
| `RN1` | 1 | 470 Ω | SIP-9 bussed, 8 resistors | LED bar series — see The LED resistors are a network |
| `RN2` | 1 | 470 Ω | SIP-5 bussed, 2 of 4 used | the last two segments |
| `R14`,`R15` | 2 | 220 Ω | axial | MIDI out |
| `R16`,`R17` | 2 | 10 kΩ | axial | line out, tip and ring — summing, see Hearing the MP3 module |
| `R18` | 1 | 4.7 kΩ | axial | fixed minimum in series with `RV2` |
| `R19` | 1 | 220 Ω | axial | MIDI in, series with `OK1`'s LED |
| `R20` | 1 | 1 kΩ | axial | MIDI in, pull-up on `OK1`'s output |
| `C1`,`C2` | 2 | 10 nF | ceramic | PWM low-pass, shunt — see Audio |
| `C3` | 1 | 10 µF, 10 V or more | radial, 5 mm | PWM DC block, + toward the filter |
| `C4`–`C8` | 5 | 100 nF | ceramic | decoupling at U1–U5 |
| `C9` | 1 | 10 µF, 10 V or more | radial, 5 mm | reservoir on the 5 V rail |
| `C10` | 1 | 100 nF | ceramic | decoupling at `OK1` |
| `C11` | 1 | 47 µF, 10 V or more | radial | bulk on the 3.3 V rail, beside `A1` |
| `C12` | 1 | 100 nF | ceramic | debounce, across `SW1` |
| `C13` | 1 | 100 nF | ceramic | decoupling at `U6` — swapped with `C16` in layout, see Decoupling |
| `C14` | 1 | 10 µF, 10 V or more | radial | bulk beside `U1`–`U4`, the bus buffers |
| `C15` | 1 | 2.2 µF or more, **non-polarised** | film, X7R, or a bipolar (NP) electrolytic | DC block on the CPC injection path |
| `C16` | 1 | 100 nF | ceramic | decoupling at `A1` — swapped with `C13` in layout |
| `LK1`,`LK2` | 2 | — | 2 pins, 2.54 mm + shunt | bypass `U6` — fit these **or** `U6` |
| `RV1` | 1 | 20 kΩ | Piher PT-6 trimmer | line-out level |
| `RV2` | 1 | 10 kΩ | Piher PT-6 trimmer | CPC SOUND injection level |
| `DS1` | 1 | 10-segment LED bar | `DIP-20_W7.62mm_Socket` | mode, meter, and an 8-bit output port |
| `OK1` | 1 | **`6N137`** | DIP-8 | MIDI in optocoupler — runs from **+3.3 V**, see MIDI |
| `SW1` | 1 | — | 6 mm tactile | **card reset**, to `A1`'s RUN pin — see Reset |
| `SW2` | 1 | — | **3-way DIP** | 1: CPC audio, 2: filter poles, 3: MP3 into SOUND |
| `SW3` | 1 | — | 6 mm tactile | **CPC reset**, to `J1` pin 40 `/BRST` |
| `SW4` | 1 | — | 6 mm tactile | **BOOTSEL**, to `P2` `BOOTSEL` (`A1` pad 8) — see Buttons and switches, and Programming |
| `J1` | 1 | — | 2×25 right-angle shrouded IDC box header | CPC expansion, MX4 |
| `R21` | 1 | 6.8 kΩ | axial | `J4` TX divider, series — see The MP3 module |
| `R22` | 1 | 10 kΩ | axial | `J4` TX divider, shunt |
| `R23`,`R24` | 2 | 22 kΩ | axial | `J8` L and R, summed to mono for SOUND |
| `R25`,`R26` | 2 | 10 kΩ | axial | `J8` L and R into the line out, kept stereo |
| `R27`–`R34` | 8 | 100 Ω | axial | series on D0–D7, between `U1` and `J1` — see Level shifting |
| `C17` | 1 | 2.2 µF or more, **non-polarised** | film, X7R, or a bipolar (NP) electrolytic | DC block on the MP3 injection path |
| `C18` | 1 | 100 µF, 10 V or more | radial electrolytic, 5 mm | **rev 3:** reservoir at `J4`, the MP3 module's supply |
| `J8` | 1 | — | **Ledino KB3SPRS**, 3.5 mm stereo, horizontal | **MP3 audio in**, from the module's headphone jack |
| `J2` | 1 | — | 1 × 4 header | UART breakout: FTDI, or anything serial |
| `J3` | 1 | — | 1 × 4 header | I2C breakout |
| `J4` | 1 | — | 1 × 4 header | **MP3**, `TX RX VCC GND` from our side, **+5 V** |
| `J5` | 1 | — | 1 × 4 header | **RTC**, `SCL SDA VCC GND` — clip `32K`/`SQW` off the module |
| `J6`,`J7` | 2 | — | 5-pin DIN 180°, PCB mount | MIDI in (`J6`) and out (`J7`) |
| `J9` | 1 | — | **Ledino KB3SPRS**, 3.5 mm stereo, horizontal | line out |
| `J10` | 1 | — | 1 × 5 header | **USB**, `VCC D- D+ ID GND` — the socket arrives on a breakout, see Programming |
| `D4`,`D5` | 2 | 5 mm LED | `LED_D5.0mm` | port activity, READ and WRITE — see `leds.md` |
| `R35`,`R36` | 2 | 220 Ω | axial | one per activity LED |
| `R37` | 1 | 10 kΩ | axial | **rev 3:** `DIR` pull-up, `U1` pin 1 to pin 20 |
| `J11` | 1 | — | 1 × 3 header | SWD: `SWD`, `SWCLK`, GND |
| — | 1 | DIP-20 socket | for `DS1` | **required**, not optional — see The socket |
| — | 1 | DIP-8 socket | for `OK1` | optional |
| — | 1 | DIP-8 socket | for `U6` | **fit even if `U6` is not** |

**Every resistor is `DIN0207`** — a ¼ W part, 6.3 mm body on 7.62 mm pitch.
An earlier draft specified `DIN0411`, a ½ W body on 12.70 mm pitch, which is
**64 mm² a resistor against 29** — 1183 mm² across the 34 of them, for no
reason. Nothing here comes close to ¼ W: the LED segments dissipate **2.1 mW**
at 470 Ω and 2.1 mA, and `R27`–`R34` carry nothing at all except during the
13 ns bus overlap.

### The LED resistors are a network

`RN1` is a **SIP-9 bussed network, 8 resistors**, and `RN2` a **SIP-5, 4
resistors** of which two are used — ten segments between them, both 470 Ω,
both out of an assortment already on the shelf. They replace what were ten
discrete resistors.

A bussed network needs all its resistors to share one node, and on the anode
side they shared nothing: each sat between a different GPIO and a different
anode. **They are on the cathode side now**, where all ten already meet at
ground. Series is series and the LED cannot tell the difference; what it
costs is the current limiting on the 8-bit output port, noted above.

LambdaSpeak 3 used the same parts — `R_Network08` and `R_Network04` — at
1 kΩ, but from a 5 V ATmega. At 3.3 V, 1 kΩ gives about 1.2 mA a segment,
which is dim; 470 Ω restores it to roughly what LambdaSpeak 3 looked like.

**`R27`–`R34` stay discrete**, and that is the other half of the decision:

they cannot be a bussed network, because each one sits between a different
connector pin and a different buffer pin and they share nothing. An
**isolated** network is the only kind that would do, and those come out
badly:

| | part | cost | area |
|---|---|---:|---:|
| eight `DIN0207` *(what is built)* | — | ~$0.25 | 234 mm² |
| two isolated SIP-10 | `4610X-102-101` ×2 | $0.98 | 163 mm² |
| one isolated 16-DIP | `4116R-1-101LF` | **$3.58** | ~140 mm², and DIP |

71 mm² for $0.98 and two parts to order is not worth it on a card this size,
and the DIP is the expensive, space-hungry thing that made the question worth
asking in the first place. There is also no clean KiCad pairing: the isolated
symbol `R_Pack05` filters on `DIP*` and `SOIC*`, and the SIP footprints are
for the bussed `R_Network` symbols, so an isolated SIP would need a symbol
drawn by hand against a pin-pairing the datasheet does not spell out.

## Where the parts come from

Only links that have been followed and checked. A wrong link in a bill of
materials is worse than none, because it gets ordered from — the jellybeans
carry no link because the part number is the identifier.

| | |
|---|---|
| `A1` Core2350B | [waveshare.com/core2350b.htm](https://www.waveshare.com/core2350b.htm) — take the **8 MB PSRAM** variant; board 1 has it and disc emulation wants it |
| `J8`,`J9` jacks | Ledino **KB3SPRS**, [datasheet](https://cdn-reichelt.de/documents/datenblatt/C160/KB3SPRS.pdf) — Reichelt C160 |
| into `J4` | **YX5300** MP3 module — [one of many](https://www.amazon.com/DORHEA-YX5300-Control-Serial-Player/dp/B09QMBNKLT/), all the same board. [Catalex manual](https://geekmatic.in.ua/pdf/Catalex_MP3_board.pdf) |
| into `J5` | **ZS-042** DS3231 + AT24C32 — [HiLetgo](https://www.amazon.com/HiLetgo-AT24C32-Arduino-Without-Battery/dp/B00LX3V7F0/), and fit an **LIR2032** |
| `J6`,`J7` | 5-pin DIN 180°, the footprint drawn from the manufacturer's drawing — see `hardware/lib/ls4.pretty` |
| `RN1`, `RN2` | a 470 Ω bussed SIP-9 and a 470 Ω bussed SIP-5 -- any maker; board 1's came out of an assortment |

**Not a part, but needed for the SP0256 story:** the 1985 SSA-1 driver, from
[CPCWiki](https://www.cpcwiki.eu/imgs/6/65/SSA-1.zip). It is what
`animated-speaking-cpc-vector-head` extracts the NRL letter-to-sound rules
from, and what the card's own `|SPO` replaces — see this repository's README.

## What it costs

Rough, at hobby quantities, for one card. Two figures are what they really
cost -- the module, and the PCB at $50 for a JLCPCB batch of five shipped to
the US -- and the rest are typical prices; the MIDI sockets and the MX4
connector vary most by source.

| | |
|---|---:|
| `A1` Core2350B, 8 MB PSRAM | $14.00 |
| `U1`–`U4`, four 74LVC245 | $2.00 |
| `J6`,`J7` MIDI DIN | $2.00 |
| `J1` CPC MX4 connector | $1.50 |
| `DS1` LED bar | $1.00 |
| jacks, trimmers, optocoupler | $2.00 |
| switches, links, headers | $1.45 |
| all 18 capacitors | $0.85 |
| **all 27 resistors and both networks** | **$0.88** |
| `U5` 74LVC32, the diodes, and the rest | ~$1.50 |
| DIP sockets for `DS1`, `U6`, `OK1` | ~$0.60 |
| **board parts** | **≈ $28** |

Then the things that are not on the schematic:

| | |
|---|---:|
| the PCB | ~$10 |
| YX5300 MP3 module | ~$5 |
| ZS-042 DS3231 + LIR2032 | ~$2 |
| micro-B breakout board, one of a ten-pack | ~$0.75 |
| micro SD card | whatever is in the drawer |
| **a complete card** | **≈ $46** |

Two things are worth reading off that table. The **passives are under $2 of
it**, which is why the resistor-network exercise was never about money — it
was about area, and there it paid: 292 mm² down to 89. And **the module and
the connectors are most of the cost**, so the way to make this cheaper is
not to shave the BOM but to build several boards at once, since the
passives come in bags regardless.

### Against LambdaSpeak 3

Costed from LambdaSpeak 3's own bill of materials, at what it would take to
build one **today** — not what it cost when it was built, since the SP0256
has appreciated a great deal since.

| | LambdaSpeak 3 | LambdaSpeak 4 |
|---|---:|---:|
| board parts | $80.78 | ≈ $28 |
| off-board modules | $42.00 | $7.75 |
| PCB | $10.00 | $10.00 |
| **total** | **≈ $133** | **≈ $46** |

The difference is almost entirely five parts:

| | |
|---:|---|
| **$50** | `U4` **SP0256-AL2** — vintage, out of production. Emulated. |
| **$35** | **Epson S1V30120** TTS click board. DECtalk in firmware. |
| $7 | `U1` ATmega644P, DIP-40 |
| $6 + $2.50 | `U2` XC9572 CPLD **and its PLCC-84 socket** |
| $2.50 | `U3` 25LC1024 EEPROM |
| **≈ $103** | **replaced by one $14 module** |

**A single SP0256-AL2 now costs more than a whole LambdaSpeak 4.** At $50 it
is not a component any more, it is a collectible, which is the strongest
argument there is for emulating it rather than socketing it.

The CPLD is the quieter saving. $6 for the chip is unremarkable; it was the
PLCC-84 socket, the JTAG header and the toolchain around it that cost. PIO
absorbs all of that — see [`pio-primer.md`](pio-primer.md).

It is not a like-for-like comparison in the other direction either: this
card also does expansion-ROM emulation, disc emulation, PlayCity, LambdaDrum,
and MIDI in *and* out.

**Treat the two figures as a ratio rather than as prices.** The $50 is
Michael's; the $35 for the Epson board is an estimate and the softest number
in either table. Both cards are costed on the same basis, so the comparison
is sounder than either total.

Off-board modules:

| Qty | Part | Notes |
|---:|---|---|
| 1 | **micro-B-to-DIP breakout** | into `J10` — **the USB socket is not on the card**, see Programming |
| 1 | **ZS-042** DS3231 + AT24C32 module, + LIR2032 | into `J5` — see The clock's header |
| 1 | **YX5300** MP3 module + micro SD | optional, into `J4` — Catalex or any clone |

**The module has an LED of its own, and it is on `GP39`.** Which is `SSA1`,
the fifth segment of the bar — so that one segment has the Core2350B's LED
permanently in parallel with it, and the module will flicker along with the
mode display in normal use. Nothing is wrong when that happens. Confirmed
on the bench on 2026-10-16 with the bar fitted: no visible dimming of either.

It is not in any Waveshare document that could be found; it was located on the
bench on 2026-10-16 by bisection with `firmware/smoke/`, holding pins high one
group at a time with nothing else fitted. **Before `DS1` and the networks are
in, it is a free proxy for the bar** — GP39 can be watched without a single
passive on the board, which is how the smoke test was confirmed to be driving
real pins at all.

**`DS1` must be red, yellow or green — not blue.** Blue and pure-green bars
are InGaN, forward voltage around 3.2 V, which is above what a 3.3 V GPIO
guarantees. See Current budget. Ten-segment bars are also the easy size to
buy; eight is the awkward one.

**The 3.5 mm jacks are the Ledino KB3SPRS**, horizontal, which is the part
these hands already have and the one `TRSMIDI` was built with. Its footprint
carries five pads: `T`, `R`, `S` and the switched `TN`/`RN`. The switch is
not used here, so those two pads stay unconnected — which is exactly what
`TRSMIDI` does, with the same plain `AudioJack3` symbol.

**`DS1` goes in a socket, not soldered down.** Pull the bar out and the
segment pins are a general-purpose 8-bit output port for the CPC, which is
what `&C4` echo-byte mode drives.

**Those pins are raw GPIO, and that is deliberate.** The series resistors
used to sit between the GPIO and the anodes, so the port came out
current-limited through 330 Ω. They are on the cathode side now -- see
below -- which is what lets one network replace ten resistors, and it means
the socket presents the GPIO directly. More drive, no protection: a short to
ground on one of those pins is the pin's problem.

That was a deliberate trade, taken on the grounds that the port is a
curiosity rather than a feature anyone is likely to use. If it ever matters,
the fix is to go back to ten discrete resistors on the anode side.

The 74LVC family is the right part for one specific reason, the same one
Perfect Paul II gives: its inputs have no clamp diode to VCC, so a 3.3 V
part tolerates 5 V in. 74HC or 74LV would conduct the CPC's +5 V into the
3.3 V rail.

## Buttons and switches

Four, and the module provides none of them -- the Core2350B's schematic
contains no switches at all, so every one is the carrier's job.

`P2`, here and under Programming, is Waveshare's name rather than ours: their
schematic groups the module's 64 pads as `P1`–`P4`, one per side, and this
project's `A1` symbol does not use those names. By pad: `VBUS` 3, `RUN` 5,
`USB_DP` 6, `USB_DM` 7, `BOOTSEL` 8, `SWCLK` 41, `SWDIO` 43.

| | connects | debounce | what it does |
|---|---|---|---|
| `SW1` | `A1` `P2` `RUN` → GND | `C12` 100 nF | **resets the card** |
| `SW2` | 3-way DIP, see Audio | — | 1: CPC audio. 2: filter poles. 3: MP3 into SOUND |
| `SW3` | `J1` pin 40 `/BRST` → GND | — | **resets the CPC** |
| `SW4` | `A1` `P2` `BOOTSEL` → GND | — | **BOOTSEL**, for loading firmware |

```
   SW1 ──┬── P2 RUN         SW3 ──── J1 pin 40 (/BRST)
         │                       └── GND
      [C12 100n]
         │                  SW4 ──── P2 BOOTSEL
        GND ── SW1               └── GND
```

**`SW1` needs `C12`; the others do not**, and the difference is worth
knowing rather than copying.

`RUN` is a level the chip watches continuously, so a bouncing contact can
reset it two or three times in quick succession. 100 nF across the switch
settles that, exactly as Perfect Paul II does on its own reset. `RUN` is
active low with an internal pull-up inside the RP2350, so no external
resistor is wanted either.

`BOOTSEL` is sampled once, during boot, while you are still holding the
button -- bouncing before or after is invisible. `/BRST` resets the CPC,
and resetting it twice in two milliseconds looks exactly like resetting it
once. Neither needs a capacitor.

**Reset is deliberately asymmetric.** The card can reset the CPC, but the
CPC's reset reaches the card only as a *signal* on GP46 -- because a machine
reset should not abandon a sample upload halfway through. The firmware
decides what a CPC reset means; `SW1` is the one that restarts it
unconditionally. (As built, the firmware learns of a CPC reset from the
`&F8FF` peripheral reset AMSDOS writes at every boot, in `cpc_bus.c`; GP46
itself is read only by the console's `d` report.)

`SW1` is also distinct from the `&FF` control byte, which restarts the
protocol but leaves flash, the sample store and the ROM number map alone.

## Programming it

The Core2350B has **no USB socket and no buttons** -- not a reset, not a
BOOTSEL. Its schematic has none, and its USB reaches the outside world
two ways: an FPC connector, or `USBD_N` and `USBD_P` on header `P2`. So the
carrier has to provide all of it, and this card needs USB anyway for the
firmware console.

**Ignore the FPC connector.** FPC is *flexible printed circuit* -- the flat
ribbon sort, like a Raspberry Pi camera cable, clamped by a small latch. Its
only purpose here is to carry USB out to Waveshare's own Type-C adapter
board, for someone using the module standalone on a breadboard. Taking USB
from `P2` instead is better in every way that matters: no adapter dangling
off the card, no fragile flex cable, and the socket goes wherever it suits
the CPC's case rather than wherever the ribbon reaches.

```
  J10  USB, 1x5 header                SW4  BOOTSEL
  ---------------------                ------------
   1  VCC   ─────── P2 VBUS             P2 BOOTSEL ──┐
   2  D-    ─────── P2 USBD_N                      [SW4]
   3  D+    ─────── P2 USBD_P                        │
   4  ID    ─────── no connection                   GND
   5  GND   ─────── GND

  J11  SWD header
  --------------
   1  P2 SWD
   2  P2 SWCLK
   3  GND
```

| net | from | to |
|---|---|---|
| — | `J10` pin 1 | `A1` `P2` `VBUS` |
| — | `J10` pin 2 | `A1` `P2` `USBD_N` |
| — | `J10` pin 3 | `A1` `P2` `USBD_P` |
| — | `J10` pin 4 | **unconnected** |
| — | `J10` pin 5 | GND |
| — | `SW4` | `A1` `P2` `BOOTSEL`, GND |
| — | `J11` pins 1–3 | `A1` `P2` `SWD`, `SWCLK`, GND |

**The socket is not on the card.** `J10` is a plain 1 × 5 header, and the
receptacle arrives on a passive
[micro-B-to-DIP breakout](https://www.amazon.com/Pinboard-MELIFE-Interface-Adapter-Breakout/dp/B07W6T97HZ)
— a 15.6 × 13.3 mm scrap of FR4 that brings the connector's five pads out at
2.54 mm in their own order, `VCC D- D+ ID GND`. So the header is pin-for-pin
the connector, and **nothing on the USB path needs a fine-pitch iron**. That
is the whole reason for it: a Micro-B receptacle is the hardest joint on the
board, and for a card people are meant to build themselves it is the wrong
place to ask for that.

Three things follow from doing it this way.

**`J10` is 1 × 5, and every other header on the card is 1 × 4.** That is
convenient rather than accidental — unlike `J2`/`J3`/`J4`/`J5`, which are
four identical headers and want reading twice, the USB header cannot be
confused with any of them.

**The breakout is unkeyed, so it fits backwards — and backwards is a
short.** Pin 1 is `VCC` and pin 5 is GND, so a reversed breakout puts the
host's 5 V on the card's ground. That is not a misbehaving card, it is a
short across the host's supply. The silkscreen reads `GND x DP DM VBUS (USB)`
-- `VBUS` is pin 1 -- so match the breakout's `VCC` to that end, and check
it before plugging in the cable the first time.

**There is no shell connection.** A 5-pin breakout does not bring the
receptacle's shield out, so the USB side of this card has no chassis ground.
For a device at full speed, on a cable a metre long, this does not matter;
it is simply gone, where the receptacle version grounded it through four
mounting tabs.

**Micro-B rather than Type-C**, on the grounds that the card is a device and
never a host. Two consequences worth knowing:

*Pin 4, `ID`, is left open.* That is what declares the port a device.
Grounding it would ask for OTG host mode, which this card has no use for.

*No CC resistors.* Those are a Type-C requirement. A Type-C socket here
would need 5.1 kΩ from each CC pin to ground before a host would supply
power at all; Micro-B needs nothing. There are Type-C breakouts in the same
form factor if you would rather have the modern cable, but they bring out
six or more pins and will not drop into this header.

**No series resistors needed.**  The module already has `R5` and `R7`, 27 Ω, between the RP2350B's USB pins
and the header, so `D+` and `D-` go straight from the socket to `P2`.

**There is no ESD protection on the data lines.** An earlier revision
carried `D3`, a `USBLC6-2SC6` across `D+`/`D-`, and it came off along with
the receptacle. A SOT-23-6 is the second-hardest joint on a board whose
whole point is that it can be hand-built, and it was there to protect a
connector that no longer sits on the card: reaching the socket through a
breakout and 30 mm of track throws most of the benefit away, since the part
only earns its keep right *at* the connector, where the discharge never gets
to travel.

What that costs, stated plainly. A socket plugged by hand is the one place
on this card a person can put two kilovolts, and USB is also the programming
path -- so recovery from killing it is SWD on `J11` with a picoprobe. The
RP2350B's own pins are all that stands there now. The Pico ships the same
way, and so do the breakouts; that is the honest argument for leaving it
out, and it is the reason to fit `J11`.

**Power sorts itself out.** `D1`, the Schottky carrying the CPC's +5 V into
the card, blocks the reverse path -- so with USB plugged in, USB supplies
the board and nothing back-feeds the expansion connector. That is the same
arrangement Perfect Paul II uses, and the Pico before it.

**To load firmware:** hold `SW4`, press and release `SW1`, release `SW4`.
The card appears as a mass-storage device; drag the `.uf2` on. Once the
firmware is running, the console's `BL` command or opening its USB serial
port at 1200 baud does the same without the buttons -- README.md, *Building
and flashing*.

**`J11` is worth fitting.** Three pins, and a Raspberry Pi Debug Probe or a
spare Pico running picoprobe will then flash and single-step the card
without the button dance -- which matters, because most of the bring-up
sequence below is firmware being changed repeatedly against unproven
hardware.

None of this costs a GPIO. `RUN`, `BOOTSEL`, `SWD`, `SWCLK` and the USB pair
are all dedicated pins on `P2`.

## Decoupling

One 100 nF ceramic at every IC, as close to its supply pin as the layout
allows, plus bulk where current is drawn in bursts.

| | |
|---|---|
| `C4`–`C8` | 100 nF at `U1`–`U5` |
| `C10` | 100 nF at `OK1` |
| `C13` | 100 nF at `U6` |
| `C16` | 100 nF at `A1` |
| `C9` | 10 µF, reservoir on the incoming 5 V |
| `C11` | 47 µF, bulk on the 3.3 V rail beside `A1` |
| `C14` | 10 µF, bulk beside the bus buffers |

**`C13` and `C16` swapped during layout** -- the plan had `C13` at `A1` and
`C16` at `U6` -- and the table gives them where they are. It costs nothing,
since every one of these is an identical 100 nF across +3V3/GND and the
labels bind nothing. Measured on rev 2 and rev 3, which place them
identically, from each capacitor's +3V3 pad to its chip's supply pin:
`C4`–`U1` 4.6 mm, `C5`–`U2` 4.5, `C6`–`U3` 4.4, `C7`–`U4` 4.5, `C8`–`U5`
6.3, `C10`–`OK1` 4.6, `C13`–`U6` 4.6, `C16`–`A1` (pad 38) 5.7. Every chip
has its decoupler within about 6 mm. (This paragraph used to give rev 1's
placement, which was never built and left `OK1` 16.6 mm from its nearest
capacitor.)

`C14` is the one that is easy to leave out and shouldn't be. `U1`–`U4` can
switch twenty-four lines within a few nanoseconds of each other on a bus
cycle, and each of those edges draws its charge from somewhere. A single
100 nF per package supplies the high-frequency part; the bulk cap is what
keeps the rail from sagging across a whole transition.

The module carries its own decoupling and its own regulator, so `C16` and
`C11` are belt and braces rather than strictly required -- but they cost
almost nothing and the alternative is finding out on a scope.

## Power

The module has its own 3.3 V regulator, so the card needs no separate one
-- the same arrangement Perfect Paul II uses with the Pico's `3V3_OUT`. The
PGA2350's is rated **300 mA** and the numbers below are worked against that;
**the Core2350B's rating has not been confirmed**, so treat 300 mA as the
working figure until it is measured or found in Waveshare's data. Feed the module the CPC's +5 V through `D1`, and run U1-U5 from
the module's 3.3 V rail.

### Two sources, one rail, one direction

```
   CPC pin 27 (+5 V) ──▷|── VBUS ──┬── A1 VBUS   (the module's regulator)
                         D1        ├── J10 pin 1 (USB, via the breakout)
                       1N5817      ├── J4 pin 3  (the MP3 module)
                                   ├── C9 10u
                                   └── C18 100u  (rev 3, at J4)
```

**`D1` points one way: anode on the CPC, cathode on the card.** Current can
flow from the CPC into the card and never the other way, so **USB cannot
feed the CPC's +5 V rail under any circumstance**. That is the entire reason
the diode is there, and being a Schottky costs 0.3 V of it.

The card therefore runs from whichever source is present, and **USB alone is
enough for programming and self-test** on the bench, with no CPC in sight.
With both connected the USB host is the higher of the two, `D1` sits
reverse-biased and the host carries the card -- still with no path into the
CPC.

One consequence worth knowing rather than fixing: `VBUS` is the module's USB
rail as well as its supply, and the Core2350B brings out no `VSYS`. So when
the CPC is powering the card, `J10` pin 1 -- and therefore the breakout
plugged onto it -- sits at about 4.7 V. That is 4.7 V on *the card's* USB
socket, not on the CPC. Every Pico on a carrier board does the same thing,
and hosts tolerate it.

**This was wrong until it was traced.** `D1`'s cathode went to a `+5V` net
that reached `C9` and nothing else, so the CPC's supply stopped at a
reservoir capacitor and the card would only ever have run with USB plugged
in.

Everything on 3.3 V is small: the RP2350B at 150 MHz with DECtalk running,
four '245s and a '32 mostly switching short traces, and the DS3231 at a
milliamp or two. The 300 mA should be comfortable, but it is a budget with a
number on it now rather than an assumption, and it has not yet been
measured on board 1.

With no amplifier on the card there is no speaker current to budget for at
all: the outputs are line level into whatever is downstream. That makes the
+5 V side almost nothing beyond the module itself, and removes the one term
that was genuinely unknown.

## Current budget, and the LED colour

The RP2350's limit is on the GPIO bank specifically, and it is generous:
**100 mA** total sourced across all GPIO (`IIOVDD_MAX`), and 100 mA total
sunk (`IIOVSS_MAX`). Separate from the core supply, which the chip regulates
internally, so speech and drums do not eat into it. (A figure of 50 mA turns
up in forum answers; it is not this part.)

The bar is the only meaningful GPIO load on the card -- everything else the
pins drive is a 74LVC input, a microamp of leakage and some switching
charge.

**The pin is not a 3.3 V source.** `VOH` is specified as 2.62 V minimum at
3.3 V while delivering the selected drive current, so a GPIO behaves like
3.3 V behind about 170 Ω. That matters more than the resistor here, and it
is what rules one colour out.

| colour | Vf | 220 Ω | 330 Ω | **470 Ω** | 680 Ω |
|---|---:|---:|---:|---:|---:|
| red, DC-10EWA | 1.95 V | 3.5 mA | 2.7 mA | **2.1 mA** | 1.6 mA |
| yellow, DC-10YWA | 2.10 V | 3.1 mA | 2.4 mA | **1.9 mA** | 1.4 mA |
| green, DC-10GWA | 2.20 V | 2.8 mA | 2.2 mA | **1.7 mA** | 1.3 mA |
| blue, InGaN | ~3.2 V | 0.3 mA | 0.2 mA | **0.2 mA** | dark |

**Red, yellow, green and orange all work. Blue does not.** Blue and
"pure green" are InGaN parts with a forward voltage around 3.2 V, which is
above the pin's guaranteed output and leaves nothing for a resistor. Note
that Kingbright's DC-10 bar graph family has no blue member at all, which is
the same fact from the other direction. If a blue bar is wanted, the fix is
to drive the segments from +5 V through a 74HCT buffer -- HCT input
thresholds are TTL, so 3.3 V drives them -- at the cost of two more SOIC-20
packages for ten channels.

**470 Ω**, then: 1.7-2.1 mA a segment on any of the workable colours and
about **20 mA** with all ten lit. 330 Ω would be a shade brighter, but 470 Ω
is what `RN1`/`RN2` are, and they are what is already in the drawer -- see
*The LED resistors are a network*. The pins stay on the 4 mA drive setting,
which `led_hw.c` sets explicitly so nobody raises it to 12 mA without
meaning to.

All ten really can be lit together: five meter segments at full scale plus
`01111` for LambdaDrum is nine, and `&C4` with `0xFF` up is eight plus two
mode lights.

Against a 300 mA module regulator, 20 mA of LEDs alongside the
RP2350 running DECtalk leaves plenty. The +5 V side is still the unmeasured
one -- with no amplifier on the card it is the module's regulator and, when
fitted, the MP3 module on `J4`.

## What flash holds

As built on 2026-11-05 (`firmware/flashdisc.c` has the map):

| | |
|---|---|
| 0 – 898 KB | firmware, of which about 388 KB is DECtalk's dictionary |
| … | free, up to 2.24 MB |
| one sector | the disc library's settings: GO, and which slot the drive's disc came from |
| 2.24 MB up | 54 flash-disc slots of 256 KB, 13.5 MB |
| one sector | the drum sample table |
| one sector | the ROM slot-to-number map |
| top − 256 KB | eight 16 KB expansion-ROM slots |
| top − 128 KB | the LambdaDrum sample store, pages 0–255 |

All of it is uploaded over USB or the protocol and survives a power cycle.
The ROM slots are 16 KB-aligned, which the PIO pointer trick requires.

Until 2026-11-05 the disc library's settings sat above the slots, in the
sector that is the drum table's: `flashdisc.c`'s `FD_CFG` and
`drum_store.c`'s `LD_TABLE_OFFSET` both worked out to `0xFBE000`, and each
write erases the whole sector, so loading a flash disc wiped the drum table
and uploading a kit wiped GO and the active slot. A documentation audit
found it. The settings moved below slot 1, so no stored disc moved; the
first boot carries them down from the old sector.

## Before routing -- the pre-rev-1 checklist, settled since

Everything above comes from the firmware side. These are the CPC-side facts
it assumed and that had **not** been checked against Amstrad documentation
or a real machine — they are the schematic's job, not the firmware's.

(Since then: board 1 has run in a CPC 464 since 2026-10-16, which checked
this list on a real machine. Item 2's measurement has not been recorded.
Item 4: injection into SOUND works, step 3b. Item 5 is settled as drawn:
`/RSET` reaches GP46 through `U4`, and the firmware acts on a CPC reset
through the `&F8FF` write AMSDOS makes at boot, in `cpc_bus.c`.)

Settled since the first draft: the pinout, ROMDIS's polarity and pull-down,
/ROMEN's behaviour, and the decode -- which turned out to need no gate.

Open at the time:

1. ~~**Daisy-chaining.**~~ **Settled: no pass-through.** A CPC has one
   expansion connector, so a card plugged directly into it blocks every
   other card unless it carries a second connector wired in parallel --
   which is what "daisy-chaining" would mean here, and what costs extra
   buffering and loading.

   This card does not do it, because it does not have to: MX4 backplanes
   already solve the problem properly and better. `MegaLambda x6` offers six
   slots with a pass-through edge connector, and its x6++ version can even
   disable IORQ per slot for cards that share I/O ranges. `LambdaBoard` and
   `CPCConnector` do the same on a smaller scale. One card with one
   connector, and the backplane handles the rest.
2. **Power budget.** Largely answered by dropping the amplifier: the 3.3 V
   side has the module's own regulator, assumed 300 mA, and sits well inside it, and
   the +5 V side is now little more than the module. Still worth measuring
   once, but no longer a question with a speaker in it.
3. ~~**Series resistors on D0–D7.**~~ **Done: `R27`–`R34`, 100 Ω each**,
   between `U1`'s A side and the connector. They bound a 5 V contention to
   50 mA during the ~13 ns overlap described below, and cost 10 ns of edge
   against the bus's ~100 pF — one percent of a 1 µs CPC cycle.
4. **The right injection level into SOUND.** `R18` + `RV2` spans 4.7-14.7 kΩ
   around the 10 kΩ both earlier boards use, so the setting is adjustable by
   ear against the AY rather than guessed. Worth confirming the range is the
   useful one — and note the CPC path now carries the full filter output
   rather than `RV1`'s attenuated one, which is what those boards do too.
5. **Whether the RP2350 should see /RSET at all.** Wiring CPC pin 41 to a
   GPIO lets the card notice a machine reset; wiring it to RUN would reset
   the chip outright, which would lose an in-progress sample upload. The
   GPIO is the cautious choice and is what the pin map shows.

One thing that *is* settled, and is worth knowing because it is a common
fault: the card does not respond during interrupt acknowledge. The read
responder needs /RD and /IORQ both low, and a Z80 interrupt acknowledge holds
/M1 and /IORQ low with /RD high, so it is excluded without needing /M1 wired
at all.

One thing to watch in the PIO, which `R27`–`R34` exist to cover: the data
buffer's direction pin and the RP2350's own pin directions change two
instructions apart -- `set pins, 0`, `mov osr, ~null`, `out pindirs, 8` -- so
for about 13 ns the buffer is enabled towards the CPC while the chip's pins
are still inputs. Brief and bounded, but it is real.

## Ideas worth keeping

**Ship with a second ROM pre-loaded.** There are eight slots and the card
only needs one for its own RSX driver. A second, loaded at the factory,
would mean the thing does something interesting the moment it is plugged in
-- the vector head, or `DKSPEECH.ROM` so a bare card can speak through a
period driver with nothing else installed.

**DSK emulation.** The card already answers the CPC bus, holds megabytes of
flash, and takes files over USB. Presenting a disk image is a much bigger
job than a ROM -- the FDC protocol rather than a read of a byte -- but the
hardware underneath it is the hardware that already works, and it would make
this a disk interface as well as a speech card. **Done, 2026-11-03:** a uPD765
and a drive, the disc in PSRAM and 54 more in flash -- see
`disc-emulation.md`.

## The next revision: what rev 3 took, and what is still open

Three changes the first board argued for, one of them by failing. **Rev 3
made the first two** (`D6`, `R37`), and added `C18` at the MP3 module; the
third is still open, and stays open: rev 3 is meant to be the last
revision. See [`rev2.md`](rev2.md).

### 1. A diode on `ROMDIS` — proven necessary

`U5` is push-pull, so it holds the shared `ROMDIS` line low for as long as
the card is powered, and any other ROM card in the machine can never assert
it. A DDI-3 running Parados lost its ROM entirely. Rev 3 puts a Schottky in
the schematic, `D6` — anode on `U5`, cathode toward `J1` pin 43; a buffer
with an output enable would have done as well. See **ROMDIS** above; board
one is bodged this way and both ROMs now coexist.

### 2. A 10 kΩ pull-up on `U1` pin 1 — cheap insurance

The RP2350 brings its pads up with the pull-down enabled, so `DIR` sits low
from power-on until `cpc_bus_init()` runs, and low means the card is driving
the Z80's data bus. **No symptom has ever been observed** — the 464 boots
cleanly every time once the polarity was right — so this is hygiene rather
than a fix. Pins 1 and 20 are directly opposite each other at the top of
the package, so it costs one resistor and no layout grief. Rev 3 has it as
`R37`.

### 3. Memory expansion — three pins, and they are not there

A DK'tronics-style RAM expansion is the obvious next capability, and this
board cannot do it at all. Three connector pins are unconnected:

| pin | | why it is needed |
|---|---|---|
| 28 | `/MREQ` | without it there is no way to know a memory cycle is happening |
| 44 | `/RAMRD` | distinguishes a banked read from a write |
| 45 | `RAMDIS` | silences the internal RAM — the whole point |

It is not merely three wires, because **there is no spare GPIO**: 47 of the
48 are used and GP47 is the PSRAM chip select. Something has to give, and the ten-segment bar is the obvious donor —
ten pins spent on decoration against three that would buy 64 KB.

**`RAMDIS` is wired-OR exactly like `ROMDIS`,** so it wants the same diode
from the start rather than after a day of debugging.

**On capacity.** The firmware uses 99 KB of the module's 520 KB, the biggest
single item being `rom_ram`'s 64 KB of slot mirrors — so **a 64 KB expansion
fits in SRAM today**, which is the classic upgrade that makes a 464 behave
like a 6128. **512 KB does not fit**, but the Core2350B ships in 0, 2 and 8
MB PSRAM variants and GP47 is its chip select, parked high by `main.c`
because nothing has used it yet. Board 1 turns out to carry the **8 MB**
variant (measured; see the module comparison above), so a PSRAM module makes
512 KB unremarkable and it is already fitted.

(Since then: as built on 2026-11-05 the firmware uses about 417 KB of the
520 KB, and `rom_ram` is 128 KB -- eight 16 KB mirrors -- so a 64 KB
expansion would still fit, with little to spare. And GP47 is no longer
parked: PSRAM is enabled at boot and holds the drive's disc, 1 MB of the
8.)

**On timing.** The budget is the same ~500 ns the ROM responder works to,
since the gate array stretches memory cycles to four T-states, and a QMI
PSRAM random read is roughly 100-200 ns into a memory-mapped window. The
DMA chain that fetches ROM bytes would work against PSRAM essentially
unchanged.

**The hard part is neither of those.** A ROM responder answers the occasional
read, and a missed one during a scan costs nothing because the firmware
simply moves on. A RAM expansion banked into `&4000`-`&7FFF` has to answer
**every** access, instruction fetches included — hundreds of thousands a
second — and a single missed cycle is a crash rather than a retry. That is a
far higher bar than anything this card does today, and it is the reason this
is a project in its own right rather than a feature to bolt on.

## Bring-up order

Each step needs only the one before it, and each has something on the host
side to check against.

0. **Confirm the module is what it says**, before anything else goes on
   the board. The module has no USB socket and no buttons of its own, so it
   goes onto the carrier first: solder `A1`, `J10` (its `VBUS` end matching
   the silkscreen), `SW1` and `SW4`, and nothing more. A blank module
   enumerates as the `RP2350` drive by itself; one already flashed needs
   `SW4` held while `SW1` is pressed and released. Then `picotool info -a`
   (it needs root or udev rules) reports the chip, the bootrom version, the
   flash size and the device's unique ID. A genuine Core2350B reports an
   **RP2350** with **16 MB**. (Corrected 2026-11-12: this step used to say
   to do it before anything was soldered to the module, which the bare
   module cannot.)

   The substitution that would actually hurt is an RP2350**A** in a board
   marked B, because this design needs 48 GPIO. **Ask the chip:**
   `SYSINFO.PACKAGE_SEL` is 0 for QFN80 and 1 for QFN60, which is the part
   telling you its own package. `picotool info -a` reports it, and so does
   the smoke test below, which needs neither root nor udev rules.

   An earlier version of this step said to toggle GP44 and GP45 instead.
   **That does not work, and it is worth knowing why:** RP2350A and RP2350B
   are the same die in different packages, so the pad logic for GP30 to GP47
   answers on both, and a read-back follows whatever you wrote whether or not
   the pin is bonded out to anything. The two honest tests are the package
   bit and an LED, because a pin that is not bonded cannot light one.

   Counterfeit RP2350 silicon is unlikely on its own terms -- it is a cheap,
   widely stocked part, and fakes cluster around expensive or scarce ones --
   but a marketplace seller shipping something other than the photograph is
   a real risk, and this check costs five minutes.

1. Power, and the chip enumerating over USB.

1a. **The smoke test**, [`firmware/smoke/`](../firmware/smoke/) -- a UF2 with
   no DECtalk, no CPC and no passives behind it. It prints the package bit,
   the chip ID and revision, the unique board ID and a heartbeat over USB,
   then walks the LED bar and the two activity LEDs, naming each segment as
   it lights so the console and the board can be read against each other.

   It is deliberately the thing with the fewest prerequisites, because the
   question it answers is *"did I just solder for an afternoon onto a module
   that never worked?"* -- and it answers it before any of the passives are
   in. **It drives GP35 to GP45, GP32 (audio) and GP27 (`DIR`, held high) --
   and, for the serial, MIDI and clock tests it gained later, GP30 as a UART
   and GP33/GP34 open-drain -- and nothing else:** the other bus pins go to
   the '245s, and GP47 is the PSRAM chip select.

   Nothing will light until the series resistors are fitted -- `R35`/`R36`
   for the activity LEDs, `RN1`/`RN2` for the bar -- which is the cheapest
   staging there is: the console half needs no components at all.

1b. **The LED bar and the two activity LEDs.** No CPC needed, and it is the
   cheapest test on the list. Check the bar reads the right way round:
   `firmware/led_hw.c` remaps the two halves so the mode group is on the
   **left**, reading `EPS SPO AM DK SSA1`, with the socket notch also left.
   `DS1` is in a socket and will go in backwards given the chance.

   **Done on 2026-10-16, and the mapping is right.** All ten segments walk,
   left to right, reading `EPS SPO AM DK SSA1` with the notch left, so the
   `led_hw.c` remap does on hardware what the disassembly said it would.
   `D4` and `D5` both light from `GP45`. The `SSA1` segment shows no visible
   brightness loss from sharing `GP39` with the module's own LED: the two are
   parallel branches with their own series resistors, about 2 mA and a few
   mA respectively, and a pin set to `GPIO_DRIVE_STRENGTH_4MA` carries that
   without sagging enough to see.

1c. **The buttons.** `SW1` resets the card, `SW3` resets the CPC, `SW4` plus
   `SW1` reaches the bootloader.

2. Audio: `sp0256/host/render_wav` produces the same WAV the board should.

2b. **The analog path, which step 2 does not touch.** `render_wav` validates
   the firmware, not the filter, the buffers or the trimmers. Fit `LK1`/`LK2`
   **or** `U6`, never both. Then walk `SW2`'s three switches and confirm each
   does what the silkscreen says — **its poles were wired 1-2/3-4 in an
   earlier draft**, which would have shorted the buffer output to ground, and
   the corrected 1-6/2-5/3-4 pairing was unconfirmed until this step was
   first run. Set `RV1` for line level and `RV2` for injection level.

   **Nothing on the card can make a sound by itself**, which is what used to
   block this step: `main.c` has no console and speech only ever starts from a
   CPC write. (Since then `main.c` has a USB console and a boot greeting --
   README.md has the table.) So `firmware/smoke/` generates its own, on GP32,
   through the same 8-bit PWM at the same 586 kHz carrier and 22050 Hz rate
   the real mixer uses — `t` for a 1 kHz tone, `v` to hold one while a trimmer
   is turned, `g` for a stepped sweep to 10 kHz, `m` to park at mid-scale.
   GP32 is safe on a part-built board because it drives `R1`/`R2` into `U6`
   and nothing else; there is no second driver on that node.

   **Done on 2026-10-16, and the chain works.** With `U6` fitted and
   `LK1`/`LK2` bare, a full-scale 1 kHz tone came out of `J9` clean on the
   first attempt, and the stepped sweep held level from 100 Hz to 10 kHz with
   nothing buzzing or rasping on any step. So the PWM, the `R1`/`R2` and
   `C1`/`C2` filter, both of `U6`'s followers, `C3` and `RV1` are all good,
   and `RV1` is set. What is left of this step is `SW2`'s pole pairing and
   `RV2`, which cannot be set until there is a CPC to inject into.

   **`SW2` was metered the same day and is right.** All four checks pass:
   pin 7 to ground open in every combination, `C2`'s lower plate to ground
   following `SW2.2`, `U6` pin 7 to `R18` following `SW2.1`, the `R23`/`R24`
   junction to `C17` following `SW2.3`, and no switch disturbing another.

   **Check `SW2`'s pairing with a meter, not by ear.** Both filter poles are
   at 15.9 kHz, so `SW2.2` is only 0.4 dB of difference at 5 kHz — inaudible,
   and no basis for deciding whether the poles are wired right. Continuity
   from `C2`'s lower plate to ground with the board unpowered answers it
   outright. `m` then gives the DC check: 1.65 V at `F` and at `U6`'s outputs,
   0 V the far side of `C3` and `C15`.

3. The CPC bus, reading and writing `&FBEE` — the first thing no host test
   can stand in for, and where `cpc_bus.pio` gets its first real test.

   **Passed on 2026-10-16, against a CPC 464.** `PRINT INP(&FBEE)` returns
   **128**, the idle status byte for the power-up mode, and the READ LED
   blips with it. The write watcher had caught over four million bus cycles
   by then and was decoding their addresses correctly.

   Three faults stood between the first attempt and that number, and they
   are worth keeping because none of them could have been found by reading
   the code:

   * **`U1`'s DIR polarity was inverted** -- see *`U1`'s direction reads
     backwards*. The card drove the Z80's data bus continuously and the 464
     showed the grey screen of death.
   * **The read responder could never match an address.** `cpc_io_read`
     does `in pins, 16` and compares against the port number, but the state
     machine was configured to shift its ISR **right**, which puts incoming
     data in the MSBs -- leaving `addr << 16` against a plain `0xFBEE`. The
     write watcher uses the same setting harmlessly because it does
     `in pins, 32`, where a full-width `IN` fills the register either way.
     Side by side the two programs look consistent, which is exactly why
     this survived review.
   * **`U4` pins 15-18 were not soldered.** Four consecutive pins, so
     `/IORQ`, `/RD`, `/WR` and `/ROMEN` never reached the Pico at all,
     while `/RSET` on pin 14 worked perfectly and every other buffer on the
     board was fine. The CPC's reads returned its own floating bus, which
     reads as a plausible-looking number and wastes an evening.

   **The tool that found the third one is worth keeping: `d` on the USB
   console.** It reports the live control lines, what the write watcher has
   seen, each read SM's program counter, and -- the decisive one -- whether
   each of `U4`'s outputs is actually *driving* its pin or merely floating
   under the RP2350's own pull-up. A '245 output beats a 50 kΩ pull, so
   flipping the pull and watching whether the level follows separates a
   dead output from a live one in software, with no scope and no magnifier.
   That is what turned "the bus does not work" into "`U4` pins 15 to 18",
   in one command.

3b. **Injection into the CPC's SOUND pin**, which needs both the bus and the
   analog path, hence its place here. `SW2.1` for the card's own audio and
   `SW2.3` for the MP3 module's.

   **Works, 2026-10-16.** The first speech came out of the 464's own
   speaker with `SW2.1` closed, which is the authentic SSA-1 arrangement --
   the original injected into the CPC's sound chip too.

   **Set `RV1` against speech, not against the test tone.** The smoke
   test's `t` and `v` play a full-scale sine and SP0256 speech averages
   well below it, easily 10 to 15 dB, so a level set against the tone will
   be low for speech. Use the tone to prove the path and set the level with
   the card actually talking.

   On the bench the line out did seem silent at first while the CPC's
   speaker was clear -- but the cause was the amplifier's own mixer
   channel, not the card and not `RV1`. Worth saying because the symptom
   points straight at the board and the board was blameless: before
   suspecting `RV1`, check the cable, the input selector and every gain
   stage between `J9` and the speaker.

   Neither output is switched. `J9` runs `U6` pin 1 through `C3`, `RV1` and
   `R16`/`R17` with nothing gating it, so if the CPC can hear the card, the
   line out carries the same audio by construction -- both come from `F`.

4. Speech: SSA-1 mode, then DECtalk.

   **SSA-1 spoke on 2026-10-16, on a CPC 464.** The first words were typed
   straight into BASIC in direct mode:

   ```basic
   OUT &FBEE,27:OUT &FBEE,7:OUT &FBEE,45:OUT &FBEE,53
   ```

   `HH1 EH LL OW` -- "hello" -- out of `J9`, in the power-up `&E2` mode,
   through the SP0256 emulation and the whole analog chain. That one line
   proves the write half of the bus as well: in an SP0 mode any byte below
   `&80` goes to `sp0256_speak_push`, so a port write and speech are the
   same test. The `OUT` path had not been exercised until then -- the
   `matched writes` the console had been counting were ROM selects, which
   share the same counter.
5. LambdaDrum, after uploading a kit with `&FE`.

   **Done on 2026-10-21, and the `&FE` upload was not needed to do it.** That
   step as written tests the upload protocol, the flash store, the engine, the
   mixer and the analog chain all at once, so a silence could be any of five
   things. `firmware/drum_kit.c` generates the same five-voice kit the host
   renderer uses -- kick, snare, hat, tom and a pitched tone -- directly into
   the store from the USB console, which isolates everything except the
   protocol. `k` builds it, `t` plays a pattern, `y` plays a scale in note
   mode. The `&FE` wire format is now a separate question, which is how every
   other step here is staged. **`DRUMUP.BAS` on the demo disc is that
   question**, and only that one -- it never plays a note. It uploads a
   512-byte pattern with `&F9` (the quiet upload; `&FE` is the same but plays
   the page back), reads it back with `&F7` and compares. The pattern is
   `(i * 7 + 13) MOD 256`, and 7 being coprime with 256 it covers every value
   twice over, `&FF` and `&EE` included -- the two that an escape slip or a
   starved read would turn up as. It uses page 255 and puts the original
   contents back afterwards, so it cannot cost you a loaded kit: a page write
   is a read-modify-write of its whole 4 KB sector, so the fifteen neighbours
   survive it too.

   **`DRUMCHK.BAS` is the one to run first**, because it answers the question
   this step kept running into. `DRUMMER`, `DRUM8` and `SEQ` all play silence
   when the store is empty, and that silence looks exactly like a broken
   engine, mixer or bus. `DRUMCHK` reads a page back over the bus and says
   whether there is anything in it, touching nothing. Page 1 of the built-in
   kit starts `7F 85 8B`, which is the signature recorded below.

   One thing to know before writing either from BASIC: a page is 512 bytes
   and **every one of them has to be read**. The card keeps serving store
   bytes in place of the status byte until the count runs out, so stopping
   early leaves it mid-stream.

   The flash store ran on hardware for the first time and is right: page 1
   reads back `7f 85 8b`, silence then rising, which is the opening of the
   45 Hz kick at full envelope. So `ld_store_write`, the erase and program,
   and parking core 1 through `multicore_lockout` all work -- the last of
   those being the one that would have hung the card outright had
   `dectalk_speak.c` not already made core 1 a lockout victim.

   Measured: `drum peak 32512` with DECtalk and the SP0256 both at zero, and
   **0 underruns across 638 buffers** while the scale played. The 97 underruns
   standing on the counter all predate it -- the boot greeting and the XIP
   stalls of the kit build itself, which is exactly when they are expected.

   **One bug, found by reading rather than by listening, and it would have
   been easy to misdiagnose by ear.** `ld_init()` was never called from the
   firmware at all. `out_rate` kept its file-scope default of 11025 while the
   mixer consumes at 22050, and the voice increment is
   `(rate << 16) / out_rate` -- so every sample would have played exactly an
   octave sharp and half as long. Nothing on the host can catch it, because
   `drum_demo` calls `ld_init()` with its own rate; and this file explains
   that the mixer runs at 22050 *because* of LambdaDrum, which makes the
   omission easy to read past. An octave is the kind of error that sounds
   plausible on a synthesised kit.

   So it was not accepted by ear. `u` on the console triggers the tone voice
   at its own root note and times how long the voice stays active: 13 pages at
   16 kHz is 6656 bytes, which must last 416 ms, and would have lasted 208 had
   the rate been wrong. Measured **415, 418 and 410 ms** over three runs. That
   confirms the output rate, the pitch arithmetic and the 16.16 accumulator at
   once, and the check is cheap enough to keep.

   **Two things still open on this stage.** The `&FE` upload has not been
   exercised on hardware -- the kit now reaches flash without it, so the wire
   format is untested rather than broken. And the sample table that note mode
   needs is RAM-only: `drum_kit.c` repopulates it with `ld_set_sample()`, but a
   power cycle leaves the sample *data* in flash with nothing describing it, so
   `y` and `u` answer "build it first" after a reset even though the kit is
   still there. `docs/stage5-lambdadrum.md` always said that table belongs in
   flash, uploaded once; it is simply not there yet.

   (Since then: the table is in flash -- `ld_table_load()` in `drum_store.c`
   restores it at boot, verified by reflashing, see `stage5-lambdadrum.md` --
   and `&F9`, the quiet half of the same wire format, runs on hardware every
   time `GHOST.BAS` does its `|PCMUP`. A `DRUMUP.BAS` result for `&FE` itself
   has not been written down.)
6. Serial, with an FTDI cable before an MP3 module.

   **Done on 2026-10-16 -- half of it until there was an SD card in the
   module.** `firmware/smoke/` gained `y` to probe the YX5300, `j` to play
   track 1, `n` to stop and `u` as a bare serial monitor on GP31. What is proven: the module is powered
   and its TX is wired, because GP31 idles HIGH -- `R22` pulls that pin to
   ground with nothing attached, so a high there is the module holding its
   own TX up through the divider -- and the UART is on the right pins.

   **The trap, which cost a flash to find:** on RP2350 `GP30`/`GP31` carry
   the UART on **funcsel 11, `GPIO_FUNC_UART_AUX`**, not funcsel 2. Asking
   for `GPIO_FUNC_UART` lands on `UART0 CTS`/`RTS` and sends nothing, with
   no error anywhere. The probe prints the funcsel back for exactly that
   reason. Same family of trap as the I²C pins, same cause: these are high
   GPIOs whose function map is not the one GP0-GP29 teaches.

   **This module never transmits, and that is the headline.** With a card
   in it, it obeys everything -- play, shuffle, next, previous, pause,
   resume, volume -- and sends back nothing at all: zero bytes, with no
   framing or overrun errors, to commands with the feedback flag set either
   way and to `0x48`, `0x42` and `0x4b`, which are queries and ought to
   answer regardless. Its TX pin is decorative.

   For an hour that looked exactly like a dead receive path, and was
   nothing of the kind. **Playing a track is what proved the link.** The
   lesson is worth more than the finding: on a module that may not answer,
   reach for the thing you can hear before the thing you have to wait for.
   An earlier version of this entry recorded "a YX5300 with no card is
   mute" as if it were about the card; the card was never the point.

   It costs the design nothing, because `&F1` is a transparent pipe and the
   CPC owns the conversation -- nothing in the firmware waits on an
   acknowledgement. But anything written later against this module must not
   either, and must not treat silence as failure.

   `firmware/smoke/` now also reports **raw bytes and UART error flags**
   when no frame parses. Reporting "no frame" as "no byte" is how a module
   that is answering gets blamed for a fault it does not have.

   **The summing node works, and was tested with both sources at once.**
   With the module's headphone jack cabled into `J8`, a track playing and
   the card's own 1 kHz tone held at the same time came out of `J9`
   together, each clearly audible. That proves `J8`, `R25`/`R26`,
   `R16`/`R17` and the summing node itself -- the one part of the output
   section nothing had touched until then -- and it is the first time this
   card has mixed two sources.

   Expect the MP3 to arrive about **6 dB down**. `R25` is 10 kΩ in series
   and `R16` runs from the same node back to `RV1`'s wiper, which `U6`
   holds at low impedance, so it shunts: a resistive mixer attenuates, and
   that is the cost of not having a second buffer. **`RV1` does not affect
   the MP3 level at all** -- it is the divider feeding `R16`/`R17` only --
   so the module's own volume command is the only control on that path.
   Around 24 of 30 matched the card's level on the bench.

6b. **MIDI in and out.** `OK1`'s current loop, `D2` across its LED, and the
   DIN wiring — `J6` pins 4 and 5 are the easiest thing on this board to get
   backwards. MIDI out first, since it needs only `R14`/`R15`; then in.

   **Both directions work, 2026-10-16, against a microKORG.** `z` plays a
   C major scale out of `J7` and the synth sounded it, so `R14`/`R15` and
   the 3.3 V loop drive someone else's optocoupler correctly -- about 3 mA
   is enough (the arithmetic is under MIDI, above). `Z` listens on `J6`
   and decoded note on and note off on channel 1 with the right note
   numbers and varying velocities, which is `R19`, `OK1`'s LED, `D2`, the
   6N137 and `R20` all passing live data.

   **Leave active sensing on.** A synth emits it constantly -- 520 of the
   787 bytes in that run -- and it is the cheapest proof-of-life the
   receive path has: bytes arriving before anyone touches a key means the
   opto works. `Z` counts realtime bytes separately and says so, because a
   bare byte count with no decoded message reads like a failure when it is
   the opposite.

   One consequence of the shared UART: sending MIDI at 31250 also reaches
   the MP3 module's RX, which is expecting 9600. It sees framing noise and
   ignores it, but it is worth knowing before the module does something
   unexpected mid-test.

6c. **The clock.** `J5`, the DS3231 on I²C via `GP33`/`GP34`, with its
   battery fitted and `32K`/`SQW` clipped off. It mounts on the back, so
   check the pin order against the module's own silkscreen before power.

   **Done on 2026-10-16.** `firmware/smoke/` gained a bit-banged I²C master
   for it — `c` scans the bus, `d` reads the clock, `k` sets it from seven
   BCD bytes sent after the key, which keeps the date out of the binary
   where it would go stale. The scan found both devices a ZS-042 should
   carry, `0x68` for the DS3231 and `0x57` for the AT24C32 beside it. The
   clock read `2000-01-01 00:23:09` — the power-on default, already 23
   minutes in, so it was ticking from the moment the battery went in. Set
   from the host, it read back exactly and then advanced in step over
   successive reads. **It then survived a full power cycle** -- USB pulled
   for ten seconds -- and came back reading the host's time to the second,
   so the LIR2032 is doing its job and the module's `32K`/`SQW` clipping
   did it no harm. This step is done on the hardware side. What is left is
   software: the firmware's own driver, against `ls4_rtc.c`'s weak hooks,
   which nothing has overridden yet. It must bit-bang, for the reason in
   The clock's header. (Since then: `firmware/ls4_rtc_ds3231.c` overrides
   them, bit-banged, and the demo disc's `RTC` passed in the 2026-11-04
   regression pass.)

7. The ROM, with the normal DMA build. (This step used to say
   `-DROM_HW_CPU_LOOP=ON` first, to prove the gate, the wiring and the image
   before the DMA chain was trusted -- that build hangs a live CPC; see
   below.)

   **First attempt, 2026-10-16. The ROM is selected, and answers too late.**

   What works: a 16 KB image loads into a slot over USB and reads back with
   its header intact; a slot takes a ROM number and persists it; the CPC's
   ROM scan reaches the card; and the DMA build does not disturb the machine.
   TFM's `LS3.ROM` — a real background ROM, type 01, name table at `&C0F6`,
   79 RSX commands — sat in slot 0 as ROM 6 throughout.

   What does not: the CPC never accepts it. The instrumentation says why:

   ```
   last numbers asked for: 6 0 5 0 4 0 3 0 2 0 1 0 7 0 7 0
   ROM selects seen: 174, of which ours: 2
   ```

   That is the firmware walking its ROMs down from 6 to 1, returning to ROM 0
   between probes, then 7 twice for AMSDOS. **ROM 6 is asked for and the card
   matches it.** It is simply not ready in time.

   **`ld_rom_select()` runs in the main loop, and that loop is 4.43 µs a
   pass** — measured, not estimated. The CPC does `OUT (&DF00),6`, enables
   the upper ROM and reads `&C000` within a few microseconds. Worse, the
   write watcher pushes its captured word only when **`/WR` rises**, so the
   select is not heard until the OUT has finished. Then `ld_rom_point_at()`
   stops the state machine, clears its FIFOs, re-primes Y and restarts it.
   The responder arms after the header read is over, and the next select
   disarms it again.

   **That conclusion was wrong, and the measurement says so.** Moving the
   select into a PIO interrupt also made it possible to time the thing
   nobody had timed: a select arms a falling-edge interrupt on `/ROMEN`, and
   the first edge with A15 high stops the clock. The answer is **17 to 20
   µs** — the CPC leaves the better part of twenty microseconds between
   `OUT (&DF00),n` and reading `&C000`. The old 4.43 µs main loop fitted
   inside that four times over. **Timing was never the fault**, and the
   argument above was confident, detailed and mistaken.

   The interrupt earned its place anyway: `polls that found a FULL fifo`
   went from 78 to **0**. The PIO's four-deep RX FIFO really was overflowing
   and discarding cycles, which is what had been eating the odd allophone.

   **The first real fault was in the DMA chain.** Both channels were given
   `TRIGGER_SELF`. That is right for `ch_addr`, which nothing else triggers
   and which must re-arm and wait on the PIO's RX DREQ. It is wrong for
   `ch_data`: that one is triggered by `ch_addr` writing its read-address,
   and on RP2350 a written `TRANS_COUNT` is a RELOAD value copied into the
   live counter on every trigger, so a plain count of 1 already re-arms it.
   With `TRIGGER_SELF` it re-triggered itself as well and, `read_increment`
   being false, transferred the **same byte** again and again until the TX
   FIFO filled. The console showed it exactly: **one byte served, `tx=4`**.

   Fixed, the chain went from **1 byte served to 15**, and `tx` idles at 0.

   **The second fault: the state machine resumed mid-program.**
   `ld_rom_point_at()` disabled it, set `Y`, and re-enabled -- but a PIO
   state machine stops at whatever instruction it was on and **resumes from
   there**, not from `.wrap_target`. It is disabled at a moment of the
   Z80's choosing, so it could restart halfway down the program: at `pull
   block` with an empty FIFO, or at `out pins` with stale data. It now
   restarts the machine and jumps the PC back to the wrap target.

   The same reasoning says it can be stopped *mid-answer*, with the data
   pins driven and `ROMDIS` asserted by the side-set, leaving the card on
   the CPC's data bus while deselected. Both are now forced back by hand on
   disable.

   **Still not accepted, and the counters are the thing to carry forward.**
   The console now reports the upper-ROM reads the CPC asked of us against
   the bytes the DMA chain served, which separates "missing reads" from
   "wrong data" -- indistinguishable from the CPC's side. The last readings
   were **5 asked / 2 served**, then **3 asked / 2 served** after the PC
   fix.

   Two things to chase from there. First, the CPC asks for very few reads
   per probe -- two or three, where a header is six -- which is what giving
   up after a bad byte 0 looks like. Second, **`ROMDIS` is asserted by
   side-set on `out pindirs`, several instructions after `/ROMEN` falls**,
   so the internal ROM is still enabled at the start of the cycle and the
   CPC may be latching its byte, not ours. That ordering is the next thing
   to question.

   The select-to-read gap is **13-140 µs** across the readings, so there is
   no timing pressure anywhere in this.

   ### The responder never turned the buffer round

   **The data bus is buffered by `U1`, whose direction is `GP27`, and
   `rom_emu.pio` never touched it.** It fetched the right byte -- the
   console proved the address was offset `+0`, the first byte of the image,
   with the correct value `01` in it -- drove that onto GP0-GP7, and the
   buffer was still pointing CPC-to-Pico. Nothing ever reached the machine.
   Once `ROMDIS` was being asserted properly it got worse, because the CPC's
   own ROM was silenced too, so it read a bus nobody was driving.

   Every earlier fix was real and none of them could have helped: they were
   all upstream of a byte with nowhere to go.

   **The fix costs a PIO block.** One GPIO has one owner, so the ROM
   responder has to live in the same PIO as the I/O read responders, which
   also drive `DIR`. That is four state machines and, after trimming, 32
   instructions exactly -- 17 for the read responder and 15 for the ROM. The
   write watcher moved to **PIO2**, which RP2350 has and RP2040 does not.

   The trimming found two instructions in `cpc_io_read` that only ran once
   (`pull block` / `mov y, osr`, now done from C with `pio_sm_exec`, the way
   `rom_hw.c` already did it) and one redundant `wait` at the end of each
   program -- the same fall-through bug in both, where answering a read and
   then falling into "sit out the rest of the cycle" blocks until the *next*
   cycle ends, losing a read that has already begun.

   **The CPC now executes code out of the card.** 74 bytes served against 45
   counted reads, at offsets `+16 +17 +18` walking the jump block and
   `+796 +797 +798 +799 +800` running straight through code. It reads the
   header, accepts it, and calls the ROM's initialisation.

   ### Step 7 passes: a ROM runs

   **2026-10-18.** `Frost_Byte.rom` -- a 1986 game, a background ROM with
   one RSX command -- was loaded into slot 0 over USB, armed as ROM 1, and
   `|FROSTBYTE` at the BASIC prompt **runs the game**. Sixteen kilobytes of
   Z80 code executing out of the card's flash, across a bus interface
   written in PIO, with the image delivered by serial.

   The counters while it runs: **16430 bytes served against 16670 reads
   asked**, and the addresses fetched read `+65 +66 +79 / +65 +66 +80 /
   +65 +66 +81` -- a tight loop with a moving index, which is what a game's
   main loop looks like from underneath.

   **Using a game ROM is what made the difference**, and it was the right
   instinct: it isolates the ROM emulation from everything else. A game ROM
   reserves memory at init and returns, so it exercises the header read, the
   accept, the init call and sustained execution without ever touching
   `&FBEE`. `LS3.ROM` had been testing the bus *and* the protocol at once,
   and failing in a way that could not distinguish them.

   **Two ROMs, live at once.** `Frost_Byte.rom` in slot 0 as ROM 1 and
   `DKSPEECH.ROM` -- the DK'tronics speech driver, `'SET UP'`, nine RSX
   commands -- in slot 1 as ROM 2. The DK'tronics ROM **announces itself at
   boot**, so its init runs and returns properly, and `|FROSTBYTE` still
   works beside it. Both images went over USB in about a second each.

   That is eight slots of expansion ROM on a card bought for speech, with no
   programmer, no EPROM and no opening the case -- and nothing else in the
   LambdaSpeak line can do it.

   **And `|SAY` speaks.** With the card put into `&E1` first -- DK'tronics
   reports `SBY` and `/LRQ` in the opposite bits to the SSA-1, so the ROM
   misreads the status until the mode is switched -- a 1985 DK'tronics
   driver detects the hardware, initialises it and talks through the
   emulated SP0256. The ROM is being served out of the same card it is
   driving.

   That is the whole stack at once, and it settles a question: the SP0256
   emulation and the status encoding are compatible with period software,
   not merely with our own test programs. Where a game like *Alex Higgins'
   World Pool* fails to find the hardware, the fault is in the
   particulars of its detection and not in the emulation -- its probe reads
   the port sixty-odd times, writes allophone `00` (`PA1`, a pause), reads
   twice more and gives up, which the protocol log shows outright.
   (Since then: on 2026-11-05 World Pool found the card in SSA-1 mode and
   spoke throughout, SHIFT+S for full speech -- the read-path fixes that
   brought Roland in Space up brought it up too.)

   **`LS3.ROM` still hangs in its init.** That was written up as a protocol
   question rather than a bus one. Disassembling the init on 2026-10-22 says
   the opposite, and rules the protocol out entirely.

   Its init is thirty-odd instructions and does two things. First it
   checksums itself: `ld hl,#C000`, then `add a,(hl)` eight times per pass
   until HL wraps, so **16384 consecutive reads of our ROM emulation**, and
   the sum less the last byte must equal the last byte. Our copy of the
   image satisfies that -- sum `6E`, last byte `B7` -- so a failure is ours,
   and it prints "LambdaSpeak III-ROM: Checksum error!" and returns with
   carry clear rather than hanging.

   Then it reads `&FBEE` exactly once:

       C346  in a,(c)          ; BC = &FBEE
       C348  inc a             ; zero if it read &FF
       C349  jr z,#C354        ; accepted
       C34B  cp #79            ; i.e. it read &78
       C34D  jr z,#C354        ; accepted
       C34F  ld hl,#C3BA       ; neither: a different message
       C352  jr #C357
       C354  ld hl,#C3E7
       C357  call #CB0A        ; print whichever
       C35A  scf               ; initialised, EITHER WAY
       C35D  ret

   `&FF` is an absent card and `&78` is a real LambdaSpeak III. We answer
   `&BF`, which is neither -- and it does not matter: both paths reach the
   same `scf`, and the only difference is which line it prints. There is no
   loop here, no poll, and nothing to disagree about. The status byte is not
   the blocker, and neither is `&C9` returning 40.

   So the hang is not in this code, which left our ROM emulation
   mis-serving a byte -- or simply a bad image in flash, since that checksum
   is the reason this ROM finds a bad byte where `DKSPEECH.ROM` cannot: its
   init reserves memory and returns, while this one pulls 16 KB through the
   emulation back to back. One wrong byte in sixteen thousand is enough.

   ### It works -- 22 Oct 2026, 18:30

   `LS3.ROM` initialises and `|LSHELP` answers. The card's own report:

       slot 1: answers to ROM 1  header 01 01 03 01  name table c0f6
                                 sum32 002c966e  ls3-selfsum ok
       the file:                 sum32 002c966e

   So the image in flash is byte-identical to the file, its own checksum
   arithmetic passes on it, and the CPC got all 16384 reads it needed. The
   emulation is good for a back-to-back 16 KB pull, which is the hardest
   thing anything has asked of it.

   **What fixed it is not established, and the honest answer is that it was
   probably never the bus.** What changed is that the image was uploaded
   again, through the rewritten loader, which waits for the card to go quiet
   before writing flash -- `multicore_lockout_start_blocking()` parks core 1,
   and the previous uploader did not wait. That is a hypothesis and not a
   measurement: the checksum report is from the same afternoon, so the
   checksum of whatever was in that slot before was never recorded, and it
   cannot be now. The one thing worth taking from it is that `ls3-selfsum`
   exists precisely so the question is answerable next time.

   Today's starvation-gate fix is the other candidate and is the weaker one:
   it is in the speech-port read path, while ROM reads are served by their
   own state machine and DMA chain. `LS3.ROM`'s single `in a,(c)` on `&FBEE`
   does go through the fixed path, but a starved read there returns `&EE`,
   which `inc a` and `cp #79` both decline -- and both branches reach the
   same `scf`, so even that could not have stopped it initialising.

   ### What a working project does differently

   `mattcallow/CPC_PICOROM` is a Pico CPC ROM emulator that works, and
   reading it corrects two assumptions in this design.

   **It does not use PIO or DMA to serve bytes at all.** `emulate()` is a
   tight `while(1)` on **core 1**, `__not_in_flash_func` so it runs from
   RAM, with the chip overclocked to 250 MHz -- the comment reads *"pick the
   lowest freq that works reliably"*. Each pass reads every GPIO at once,
   and if `/ROMEN` is low it drives the bus straight from a RAM array
   indexed by the address bits. So a CPU can do this, given a core that does
   nothing else. Our `ROM_HW_CPU_LOOP` failed because it went through the
   *main* loop, which also runs the audio mixer; that is not the same thing
   at all.

   **The ROM-number test lives inside the serving path**, as
   `if (rom_bank == NO_ROM) release;`. There is nothing to arm or disarm, so
   none of the faults this card has had -- a state machine resuming
   mid-program, bytes missed after the first of a selection, the bus left
   driven while deselected -- can arise there. Every one of ours came from
   enabling and disabling a state machine around the selection.

   **And `ROMDIS` on their board is tied to 5 V**, permanently asserted,
   because the Pico supplies the lower ROM and every upper ROM. That is not
   available to us, since the whole point here is coexisting with the
   machine's own ROMs and a disk interface. But it says plainly that nobody
   drives `ROMDIS` per read cycle.

   **Which is what this card was doing.** `ROMDIS` came from the PIO's
   side-set, asserted on the `out pindirs` that turns the data bus round --
   several instructions after `/ROMEN` falls. `ROMDIS` has to be true for
   the *whole* of a read: assert it late and the machine's own ROM is still
   enabled at the start of the cycle and drives the bus itself, which is
   exactly what "byte 0 reads wrong and the CPC gives up after two or three
   reads" looks like. It was then made a plain output, held for as long
   as one of our slots was the selected bank -- and that crashed the CPC,
   because `ROMDIS` also silences the lower ROM the firmware runs from. Since
   2026-10-18 it is side-set on the first instruction of `upper`, about 13 ns
   after `/ROMEN` falls, and lasts exactly one upper-ROM read -- see
   `sp0256/src/rom_emu.pio`.

   **`-DROM_HW_CPU_LOOP=ON` cannot be used against a live CPC**, which this
   step's own instructions got wrong. It hands the address to the main loop
   and waits for the byte to come back:

   ```c
   uintptr_t p = (uintptr_t)pio_sm_get(rom_pio, rom_sm);
   pio_sm_put(rom_pio, rom_sm, *(const uint8_t *)p);
   ```

   A Z80 memory read allows about 250 ns; the loop comes round every 4.43 µs
   at best. Tried first, as instructed, it hung the 464 solidly — the card
   asserting `ROMDIS` and then failing to supply a byte. It is good for
   proving the PIO sees addresses on the bench, and nothing more.

   **Loading a ROM is `ROM` on the USB console** (a bare `R` then): a slot
   byte, a ROM-number byte, then 16384 bytes. `n` prints the slots, their
   numbers, each image's header, the select log and the loop period. A ROM
   number of **255 disarms a slot**, which is how the machine was recovered
   from that hang without touching the hardware. Images arrive at run time and
   are never committed or built in — the ROMs people run on this card are not
   ours to ship.

Steps 1b, 1c, 2b, 3b, 6b and 6c were added on 2026-10-02, when the original
seven turned out to leave the LED bar, the buttons, the whole analog path,
MIDI and the RTC untested by anything.

## The SSA-1 detection, and the stale status byte

Amstrad's own `SSA1_DEMO.DSK` and Roland in Space both refused to speak,
reporting "SSA1 not operational", while `DKSPEECH.ROM`'s `|SAY` worked
perfectly through the same port hardware. Four plausible causes were tested and
eliminated first — swapped SBY//LRQ bit positions (the LambdaSpeak 3 CPLD
settled it: they were already right), the low six bits reading as zero instead
of floating high, the two emulations answering on each other's ports, and stale
status surviving a port write. Three of those were real defects and are fixed,
but none of them was this one.

The BASIC loader on the demo disk says, in effect:

```basic
IF INP(&FBEE) AND &C0 <> &80 THEN PRINT "SSA1 not operational"
```

`&C0` is SBY and `/LRQ`, and `&80` means *idle, and able to accept an
allophone*. An idle emulation computes exactly that: `sby=1`, `/LRQ` low, so
`0x3F | 0x80 = 0xBF`, and `&BF AND &C0 = &80`. The value was right. It just
never reached the CPC.

The read responders are fed from the main loop, and the refill used to say:

```c
while (!pio_sm_is_tx_fifo_full(pio, sm)) pio_sm_put(pio, sm, status);
```

with a comment arguing that "when nothing is in flight the byte is the same
every time, so the FIFO is filled and the refill cost disappears". The premise
is false. SBY and `/LRQ` move as speech starts and stops, and the boot greeting
speaks 26 allophones — long enough to pack four copies of the *busy* byte into
every read FIFO. When the greeting ended, `ls4_proto_status()` duly started
returning `0xBF`, and nothing was pushed, because the refill only tops up a
FIFO that is not already full. The CPC was handed `0x3F` from several seconds
earlier, four reads in a row. `&3F AND &C0 = &00`, and the demo gave up before
speaking a word.

DKSPEECH never noticed because it polls in a tight loop *while* speaking: it
drains the stale bytes itself, and looks only at the busy bit, which was the
stale value anyway.

The deep FIFO has to stay — two consecutive `IN A,(C)` on a 4 MHz Z80 are
closer together than one pass of the main loop, and a state machine that finds
its TX FIFO empty stalls in `pull` without driving the bus, so the CPC would
read the floating bus instead of us. So the fix keeps the depth and throws the
contents away the moment the value changes, which for a status byte that moves
at speech rate costs nothing. A mode change invalidates it too: disabling a
state machine does not empty its FIFO, and the next mode reports its bits
differently.

The lesson is narrower than "don't cache": it is that a comment asserting a
value is constant is a claim worth checking against the thing that produces it.


### Roland in Space, and the 4 µs read

Getting the SSA-1 demo disk to run did not get Roland in Space to speak. The
guess was partial address decoding, which turned out to be wrong twice over:
LambdaSpeak 3's CPLD decodes all sixteen bits too (`iADR[15:0] == 16'hFBEE`),
and disassembling the game showed it uses only the addresses we already
answer. What it does with them is the problem.

Reading the sectors out of `ROLAND_SSA1_A.DSK` and looking for `LD BC,&FBxx`
followed by an `ED 78`/`ED 79` found the detection routine whole:

```
01 ee fb     LD BC,&FBEE
cd 19 bd     CALL &BD19        ; MC WAIT FLYBACK
ed 78        IN A,(C)
e6 c0        AND &C0
fe 80        CP &80            ; stage 1
20 22        JR NZ,+&22        ; -> the DK'tronics probe at &FBFE
af           XOR A             ; allophone 0
ed 79        OUT (C),A
ed 78        IN A,(C)          ; immediately
e6 c0        AND &C0
fe 40        CP &40            ; stage 2
20 17        JR NZ,+&17
dd 2a 00 00  LD IX,(0)         ; three of these, a deliberate delay
dd 2a 00 00
dd 2a 00 00
ed 78        IN A,(C)
e6 c0        AND &C0
b7           OR A
20 04        JR NZ,+4          ; stage 3
3e 41        LD A,&41          ; 'A' -- SSA-1 found
```

Three reads, and between them a complete specification of the part:

| when | wants | meaning |
| --- | --- | --- |
| idle | `&80` | SBY=1, /LRQ low |
| ~4 µs after the `OUT` | `&40` | SBY=0, /LRQ **high** — the ALD latch is full |
| ~25 µs after the `OUT` | `&00` | SBY=0, /LRQ low — latch taken, still speaking |

The timings come from the T-states: the `IN` after the `OUT` is some 12-16 T,
and the second `IN` another 93 T behind the three `LD IX,(nn)`, at 4 MHz with
the CPC's bus stretching.

Two things were wrong. The smaller one was `/LRQ`: the firmware modelled the
ALD latch with the software queue, so one allophone outstanding still read
"can accept", and stage 2 got `&3F` instead of `&40`. A real SP0256 raises
/LRQ the instant ALD is written and drops it when the sequencer takes the
latch, microseconds later -- so that is now modelled in time, with a 12 µs
window that outlasts stage 2 and is over before stage 3. Tying it to the real
handoff would not do: that happens in `sp0256_speak_next_sample()`, at the
SP0256 sample rate, which is 100 µs at 10 kHz -- four times too late.

The larger one was architectural. The status byte is pre-computed into the
read FIFOs, because a state machine that finds its TX FIFO empty stalls in
`pull` without driving the bus. The main loop refills it, once every 4.43 µs.
Stage 2 reads 4 µs after the write, so the CPC was being handed the idle byte
that had been queued *before* the write, and concluded nothing had reacted.
Clearing the FIFOs when the write is processed -- which the firmware already
did -- happens in the main loop, one pass too late to help.

LambdaSpeak 3 never had to solve this, which is worth being clear about. Its
CPLD takes `i_SPO256_SBY` and `i_SPO256__LRQ` as *inputs*: the SP0-based modes
run a real SP0256-AL2, optionally fitted, and the CPLD routes that chip's own
status pins onto the data bus combinatorially. Its README is explicit that
those modes "are not using buffered input, and speech is synchronous". So the
handshake came free, out of silicon, with no latency to make up -- and Roland
in Space works on LambdaSpeak 3 on video (youtu.be/E_u7NzCXM1k?t=17).

Here there is no chip. Everything above is the cost of synthesising in
software what LambdaSpeak 3 read straight off a pin.

So the write ISR now produces the edge itself. It already had to, for the
upper-ROM select; this is the second thing that cannot wait. On a matched
write to a speech port it tells the core its latch is full and fills the read
FIFOs with the busy byte, which needs no computation -- SBY low because an
allophone was just handed over, /LRQ high because the latch holds it. The main
loop keeps the steady state and takes over when the window expires. A
generation counter stops it undoing the ISR's work with a byte it computed
before the write landed.

`'h'` on the console replays the whole timeline against the firmware and
prints what the CPC would have been handed, because 4 µs is not something to
check by eye:

```
  idle      : bf  AND C0 = 80  want 80  ok
  +4 us     : 7f  AND C0 = 40  want 40  ok
  +25 us    : 3f  AND C0 = 00  want 00  ok
```

The game probes `&FBEE` for the SSA-1 first and `&FBFE` for the DK'tronics
only if that fails, and the DK probe reads before it writes. That is why the
failure looked the way it did on the bench -- one write, and no second one:
stage 2 failed, the DK probe bailed on its own first read against a port that
SSA-1 mode correctly leaves high-impedance, and the game gave up.


### Why Roland in Space took five goes to fix

The handshake from the disassembly was right the first time, and the firmware
reported the right bytes the first time -- `'h'` on the console said so at
every stage of this. What was wrong was *when* the CPC got them, and that
turned out to be four separate defects stacked on one root cause. Each one
hid the next, and none was deducible from the symptom, which never varied:
first run silent, second or third run speaks.

The root cause, in one line: **`SBY` was derived from the allophone queue, and
the allophone queue is filled by the main loop.**

1. **18 µs to prime the FIFO.** The write interrupt put the busy byte in the
   read FIFOs, but the path ran from flash through an XIP cache that core 1
   thrashes with DECtalk, and after a few hundred seconds of gameplay none of
   it was resident. The SSA-1 budget is 4 µs. Fixed by moving the handler and
   everything it calls into RAM, and inlining the one cross-unit call so no
   veneer in flash remained. 18 µs became 1-2.

   This was also why the symptom moved around: each run left the path warmer,
   so a second or third attempt could win.

2. **2 µs is still a coin toss.** The watcher reports a write when `/WR`
   rises; the I/O cycle of the `IN A,(C)` after an `OUT (C),A` begins about
   2 µs later, and the state machine pulls its byte at the *start* of that
   cycle. Fixed by cutting the critical section to three register writes --
   clear one state machine's FIFO, put one byte in it -- and doing the mirror
   port, the stale bytes, the trace and the statistics afterwards. 2 µs
   became 0.

3. **The main loop called the chip idle, 2 µs after it was handed an
   allophone.** `SBY` came from the queue, the queue is filled by the main
   loop from the watcher's ring, and the write had not got there yet. So the
   main loop computed the idle byte, found it differed from what the
   interrupt had just written, and overwrote it. Fixed with a latch window:
   for 12 µs after an ALD write the chip reports busy whatever the queue
   says, which is what the real part does anyway.

4. **The gap is not 12 µs.** Measured, the allophone took **43 µs** to get
   from the ring into the queue. So when the alarm released the latch the
   main loop said "idle" again and clobbered the third byte. Fixed with an
   explicit *written but not yet queued* flag, set by the interrupt that sees
   the write and cleared by the queue push itself -- a handshake rather than
   a timeout, which is the difference between this fix and the one before it.

The trace is what made each layer visible, and three additions to it did the
work. The `W`->`P` latency figure exposed the flash problem. Making the PIO
report the byte it actually served -- one instruction, the last free slot in
pio0 -- exposed stage 2 being handed `bf`; before that every read in the
trace was showing what the firmware *believed*, not what the CPC received,
and those two had been diverging the whole time. An `M` marker on main-loop
reloads exposed the overwrite in point 4, which was otherwise invisible: the
alarm was doing its job correctly and being undone 6 µs later.

Two lessons worth keeping. Instrumentation that reports intent rather than
outcome will confirm whatever you already believe -- the first version of
this trace agreed with the firmware at every step while the CPC was getting
something else. And a 50 Hz background poll from an unrelated ROM
(`DKSPEECH.ROM` reads `&FBFE` on every frame flyback, whether or not we are
in a DK mode) filled all 64 trace slots in 1.3 seconds and flushed the
evidence before it could be read, which cost two rounds on its own.

The working sequence, first attempt:

```
  +8    R  fbee  00bf  AND C0 = 80    stage 1
  +0    P  fbee  007f                 primed, 0 us
  +11   R  fbee  007f  AND C0 = 40    stage 2
  +2    R  fbee  003f  AND C0 = 00    stage 3
  +1017 W  fbee  001a                 a real allophone: detected
```

**Verified 2026-10-21:** four cold resets with the USB cable pulled, so the
card ran on CPC power alone, and three warm resets. Roland in Space spoke on
every one, on the first attempt, and `SSA1_DEMO.DSK` still passes. The cold
runs matter more than the warm ones: with USB out and power cycled there is no
warm XIP cache to borrow, which is the condition that used to lose.

### Still open: the read FIFOs do run dry

`pull noblock` on an empty TX FIFO is `MOV OSR, X`, and X holds the sampled
address -- so an underrun does not stall, it quietly serves `&EE` for
`&FBEE`. The counter says it happens: 236 times during one run of Roland,
all inside the game's tight polling loop rather than in the detection. It
appears to be harmless there (`&EE` masks to `&C0`, which a wait-for-ready
loop simply treats as "not yet"), but it is luck, not design.

The proper fix is to stop pre-loading the byte and have the state machine
fetch it during the bus cycle, the way the ROM responder already does: push
to request, DMA supplies, pull, drive. That needs two instructions pio0 does
not have -- it is full, 32 of 32 -- and the read responders cannot move to
pio1 alone, because they share `DIR` and `D0`-`D7` with the ROM responder and
a GPIO has one PIO owner (*The responder never turned the buffer round*,
above). Moving both comes to 34 instructions against pio1's 32, so it is a
redesign rather than a move. Worth doing before trusting this on games that
poll harder than Roland does.

### And it stopped being harmless -- 22 Oct 2026

It was luck, and the luck ran out on a stream. The underrun itself is still
there; what it cost was a byte of the `&E9` reply.

The download DMA writes 8 bits at a time into a 32-bit FIFO register and does
not clear the upper bits, so a perfectly good streamed byte reads back above
`0xFF` and looks exactly like an underrun. Rejecting it blocked the read
event and froze the stream on its first byte, 262002 "starved" reads deep --
and the fix for that was to trust every word above `0xFF` while the DMA owned
the FIFO, on the grounds that a read could not starve by construction while
it did.

It can. The trace showed reads coming back as `fbee`, the sampled address,
with the DMA live. Each one advanced `dl_off` without handing the CPC a byte,
so the stream closed one read early; the teardown then cleared a TX FIFO that
still held the last byte and refilled it with status copies. The vector head
read that status as its final allophone. Its `sayhook` masks with `#3F`, and
every SP0256-mode status byte -- 3F, 7F, BF, FF -- has the same low six bits,
so all four become allophone 63, BB2: a voiced plosive, left sustaining at
the end of the sentence. Mike heard it as a drone, then as an "EH", and his
own test case -- typing `THERE.!` -- turned an intermittent fault into one
that fired every time.

The two cases were distinguishable all along, and the PIO was already handing
over what was needed. An underrun serves X, so the word equals the port. A
byte the DMA put there comes back duplicated into both halves -- `aa` ->
`aaaa`, `04` -> `0404` -- and the port's halves differ, so the two can never
collide. The gate compares against the port now, not against `0xFF`.

Three things worth keeping from it:

  - "It cannot happen by construction" is a claim about code, and there was a
    counter sitting next to it that disagreed. Read the counter.
  - A guard written for the wrong reason can still be right. The pre-sequence
    read guard added the same morning never fired once, and the comment on it
    says so rather than taking credit.
  - The flaky clock getters were the same bug all along: one lost byte out of
    a short reply is exactly "sometimes right, sometimes wrong, sometimes no
    sentinel". A fault that reads as unreliable is usually one race, not
    several bugs.

### Roland again, and the clear that undid the alarm -- 4 Nov 2026

Roland in Space went silent again, in the regression pass after the flash disc
work, and spoke after a reset. The same symptom as October, and this time the
cause was a line left over from before the October fixes.

When the main loop drains a write to the speech port it used to clear every
read FIFO, on the reasoning that up to four copies of the pre-write status were
sitting there. That was right before the write interrupt primed the FIFOs
itself. Since then the FIFO holds the busy byte from the instant of the write,
and the alarm's taken byte 12 us later -- so the clear, arriving a pass later,
threw the taken byte away and left the port **empty** until the refill at the
end of the same pass. The game's third read, about 30 us after its write,
landed in that gap often enough:

```
  L  fbee  003f  tx=4                 the alarm: four copies of the taken byte
  r  fbee  0078  tx=0                 18 us later the third read finds none
  R  fbee  fbee  AND C0 = c0          served the address, &EE -- "no SSA-1"
  M  fbee  003f  tx=0                 the main loop's refill, too late
```

Each queued write now carries whether the interrupt primed for it, and the
drain clears only when it did not. Verified the same evening: the third read
came back `3f` with the FIFO still full, and Roland spoke on three CPC power
cycles in a row.

Two smaller things fell out of the same reading. The "status changed" test
compared the held copies of the two ports lent to the disc controller, which
nothing updates while they are lent, so during every utterance each pass
counted as a change and the speech port was cleared and refilled under the
CPC's polling. And a write to the `&FAEE` mirror would have primed the FDC's
lent state machine with a speech status byte. Both are guarded now.

The trace only holds 64 events from the moment it is armed, so for a fault
that happens after a disc load: load, re-arm it with `c` on the console, then
`RUN`.

## Disk emulation: how feasible?

Asked 2026-10-21. The verdict is that it is very feasible, and that the
difficulty is *breadth*, not timing -- which is the opposite of everything
that made the SSA-1 work hard.

### Why the timing is the easy part

On a CPC the uPD765 is **polled**. Its `INT` and `DRQ` lines are not
connected, so AMSDOS reads the Main Status Register, waits for `RQM`, and only
then touches the data register. **The controller sets the pace, and we would be
the controller.** Nothing is on a four-microsecond deadline the way the SSA-1
status byte was; if we are not ready we report not ready and the CPC waits.
That single fact is what makes this a tractable job rather than a repeat of the
last one.

Better still, the execution phase is a natural fit for the hardware. A sector
read is 512 sequential bytes out of a buffer, which is a DMA channel with an
incrementing read address feeding the state machine's TX FIFO on its own DREQ
-- no CPU in the byte loop at all, and no chance of the starvation described
above. It is the same shape as the ROM responder, which already works.

**The working document is now
[`docs/disc-emulation.md`](disc-emulation.md)**, which carries the measured
decode, the measured command set and the specification. What follows here is
the feasibility study that preceded it.

### Decided 2026-11-02: tier 2

**Tier 2, the uPD765 emulation.** Michael's reasoning, and it settles it:
tier 1 has already been done elsewhere -- the **M4 card** reaches disc images
by patching the firmware -- so building it again would add nothing the CPC
world does not have. Tier 2 is the ULIfAC route, and the thing neither of
them gives you is **software written for the controller**: anything that
drives the FDC directly rather than going through AMSDOS.

That makes the controller itself the deliverable, and the pieces are already
sized: `pio1` is free (as built, the controller borrows pio0's responders
instead -- see below), the decode is measured, the image has somewhere to
live, and `dsk.c` reads the container.

### Two tiers, and they are very different jobs

**Tier 1 -- our own disk ROM, no controller emulation.** Put a ROM of our own
in a slot that implements the AMSDOS jump block, and have it move sectors
through a private port of our choosing with whatever protocol suits us. No
uPD765 at all. This works for anything that goes through AMSDOS or BIOS calls,
which is most BASIC software and a good share of games. Days of work, not
weeks, and almost all of the pieces exist: ROM slots, port decode, USB upload.

**Tier 2 -- real uPD765 emulation** at `&FB7E`/`&FB7F` with motor control at
`&FA7E`, and the user's own AMSDOS or Parados in a ROM slot. This is what makes
software that drives the controller directly work. The command set AMSDOS
actually uses is small -- SPECIFY, RECALIBRATE, SEEK, SENSE INTERRUPT STATUS,
SENSE DRIVE STATUS, READ ID, READ DATA, WRITE DATA, FORMAT TRACK -- so perhaps
nine commands, each with a command, execution and result phase.

### What it costs us, concretely

- **pio0 is full**, 32 of 32 instructions, and its four state machines are
  spoken for. Disk emulation goes in **pio1**, which is entirely free: four
  state machines and 32 instructions, enough for the two or three extra port
  matchers this needs. (As built it did not: every responder drives `D0`–`D7`
  and `DIR`, and a GPIO has one PIO owner, so the controller borrows two of
  pio0's three read responders, `&FAEE` and `&FBFE`, on demand -- `fdc.c`,
  and `disc-emulation.md`.)
- **PSRAM, not flash.** Written here on 2026-10-21 as a flash problem, and
  that is no longer the answer: board 1 has **8 MB of PSRAM** fitted, measured
  2026-10-30. A standard 180 KB CPC disc is 40 tracks x 9 sectors x 512 bytes
  = 184,320 bytes, so 8 MB holds forty of them with the mounted image living
  somewhere with **no wear limit and no erase stall at all**.
- **Which makes writes ordinary rather than awkward.** The original note here
  said to buffer writes in RAM and commit them on an explicit command, or ship
  read-only first, because a flash erase stalls XIP for milliseconds. Against
  PSRAM a sector write is just a store. Flash then becomes the *library* --
  images at rest, written when the user says so -- and PSRAM the mounted disc.
- **The ROM is not ours to ship.** AMSDOS and Parados both arrive over USB,
  exactly as ROMs already do, so the licensing question never arises. Same rule
  as `LICENSE-NOTE.md`.
- **It cannot coexist with a real DDI-3**, which answers the same ports. That
  is a mode switch, not a problem.

### The real risk

Copy protection. Standard DATA and SYSTEM format images are straightforward;
Speedlock and its relatives use out-of-order sector IDs, 8192-byte sectors,
missing sectors and weak bits, which need the Extended DSK format and a
faithful READ ID. Expect plain software to work early and protected originals
to be a long tail -- and do not promise the long tail.

**Measured, 2026-11-02.** Every `.dsk` on this machine was parsed to see how
much of that tail is actually present: **107 CPC images, 4,518 tracks, 40,644
sectors -- and all of it plain.** Nine 512-byte sectors a track, contiguous
IDs, not one 8192-byte sector and not one out-of-order ID. What it did show is
that **71 of the 107 are EXTENDED format and only 36 are standard**, so
EXTENDED is simply what the dumping tools emit and is no indication of
protection. The reader therefore needs EXTENDED on day one and needs none of
the exotic geometry on any day. (The same sweep found 1,278 further `.dsk`
files that are Apple II images from the other project -- a reader must check
the `MV - CPC`/`EXTENDED` signature and not the extension.)

### Prior art, looked up 2026-11-02

Gotek and HxC emulate at the *drive* level, down the 34-way cable to a real
controller, which is a different problem from ours. Controller-level emulation
on the expansion bus has been done, twice, and both are partial:

* **kernelcrash's STM32F407** loads DSK images from SD and emulates the
  uPD765. Reads only -- no writes, no READ TRACK -- and **464 only**, because
  a 6128 already contains the very controller it emulates. Its disc-swap trick
  is worth stealing outright: `OUT &FB7E,25` selects `CPC025.DSK`, reusing a
  port the FDC only ever reads.
* **A PIC 18F47Q10 project** (Great Cow BASIC forum) pairs a CH376 USB host
  module with ROM and 765 emulation. Its author calls the FDC the hardest part.
* **ULIfAC** (Michael's pointer, and the closest precedent by some way) is a
  shipping multi-function board -- Retro WorkBench on Tindie -- offering
  **"full read/write access to DSK images of both AMSDOS and PARADOS
  formats"**, four images selectable on the fly, an ESP8266 for WiFi and PC
  file access, a 16-ROM board, and a RAM expansion that "converts a CPC 464 to
  a CPC 6128". CPCWiki records the DSK and EDSK support as working "in a
  limited fashion", with **protected disks not supported**.

  Its architecture is the interesting part, and it is the one being proposed
  here. It runs on a **464**, which has no disc interface at all, and one of
  its RSX commands is "instant load of Parados ROM" -- so the board must be
  presenting a controller of its own and serving the disc ROM out of its own
  ROM board. (The product page does not say "uPD765" in as many words; that
  the board emulates at controller level is an inference from a 464 getting
  read/write DSK access, which is not otherwise possible.) Exactly the shape
  this card would take: **AMSDOS or Parados in a ROM slot, the controller in
  PIO, the image in PSRAM.**
* **Hans Huebner's `cpc-floppy-controllers`** is **not** emulation and should
  not be filed as prior art for it: it is a hardware reproduction of the
  Vortex F1-D, captured from an original PCB, carrying a **real controller
  chip** with TTL or a CPLD for the address decode and a Flash ROM acting as a
  universal ROM box. Its own description gives it away -- the `rom-cpld`
  variant adds "an operating system ROM *to drive the floppy disk
  controller*". Useful for the **wiring** around a controller, and for what a
  CPC expects of one; it says nothing about emulating it.

So the approach is not merely feasible, it is **shipping**: writes work,
protected discs do not, and a 464 can be given a disc it never had. "Nobody
has shipped a *complete* one" remains the honest position, and ULIfAC marks
where the realistic ceiling sits.

For the controller itself, **`lib765`** is a standalone uPD765a emulation used
by the PCW, CPC and Spectrum +3 emulators -- the obvious reference, with the
same caveat as everything else here: it implements what the BIOS uses and
leaves DMA, multisector and multitrack incomplete.

### The decode, measured 2026-11-02

The emu198x project records that the reference documentation gives the FDC
decode as `A7 = 1` while MAME decodes `&FB7E` with `A7 = 0`. Those cannot both
be right, and the card has to match the machine rather than the document -- so
it was measured instead of argued about. A tap over the whole of `&F000`-`&FFFF`
in MAME, on a `cpc6128` with the demo disc, recording every distinct I/O
address AMSDOS touches while it does a `CAT`:

| address | what | accesses | A10 | A8 | A7 | A0 |
|---|---|---:|:---:|:---:|:---:|:---:|
| `&FB7E` read | Main Status Register | 63,851 | 0 | 1 | **0** | 0 |
| `&FB7F` read | data register | 2,085 | 0 | 1 | **0** | 1 |
| `&FA7E` write | motor control | 4 | 0 | 0 | 0 | 0 |
| `&F8FF` write | peripheral reset | 1 | 0 | 0 | 1 | 1 |

**`A7` is 0.** MAME is right and the documentation is not, at least as the
CPC's own disc ROM uses the ports. So the matcher this card needs is
`A10 = 0` with `A8` choosing controller (1) from motor (0), and `A0` choosing
the data register (1) from the status register (0). Nothing else in
`&F000`-`&FFFF` belongs to the disc at all -- the `&F4xx`/`&F6xx`/`&F7xx`
traffic in that capture is the PPI and the AY, and `&F5xx` is the CRTC.

**The access counts say more than the addresses do.** Sixty-three thousand
status reads against two thousand data reads, for one directory listing: a
ratio of thirty to one. That is the polled model from the top of this section
seen in the wild, and it says where the effort goes. The Main Status Register
is the hot path by a wide margin, it is a single byte, and serving it is the
same shape as the ROM responder that already works. The data register is
comparatively idle.

`&F8FF` is the expansion peripheral reset, written once at boot. Worth
answering.

Reproduce with `-video none -nothrottle`, a read and write tap over
`&F000`-`&FFFF`, and ` CAT` typed at the prompt.

**Decided 2026-11-02: do not buy a ULIfAC to study.** Its author is
**ikonsgr**, of [Retro WorkBench](http://retroworkbench.blogspot.com), and the
site carries descriptions and firmware *binaries* rather than source --
releases go out as files attached to CPCWiki forum posts and are flashed over
USB-to-serial or with a PICkit. No source repository appears to exist, so a
board would be a black box: observable on the bus, silent about how it works.

One encouraging fact did come out of looking: the USIfAC II and ULIfAC line is
built around a **PIC microcontroller**. If a PIC can carry controller
emulation alongside USB mass storage, an RP2350B with four unused PIO state
machines has room to spare. The references that matter are open already:
**MAME's `upd765.cpp`**, which is complete and tested and whose CPC drivers
are installed here, and **`lib765`**. Buy one only if something behavioural
turns up that neither MAME nor the documentation explains; note it could not
share the machine with this card in any case, since both answer the same
ports.

**A licence trap to avoid while reading them.** MAME and lib765 are **GPL-2**
and this project is **GPL-3**: GPL-2-only code cannot be copied in. They are
documentation of *behaviour* -- read them for the command and result phases,
then write our own. With about nine commands to implement that is no
hardship, and it is the same rule that already keeps the DECtalk core and
TFM's ROM out of this repository.

**And there is no reference board to watch.** Michael does not own a ULIfAC,
so nothing can be probed to see what a working implementation actually puts on
the bus. That makes **MAME the oracle** for this piece, exactly as it was for
`|MIDIPIANO`: a 464 with a DDI-1 chained, a write tap on the FDC ports, and
Parados or AMSDOS driven from BASIC will say which addresses are really
decoded and in what order the controller is asked for things. Settle the `A7`
question there before a line of PIO is written -- it is free, and the
alternative is finding out on hardware.

**Two CPCwiki facts that confirm the timing analysis above**: the Main Status
Register can always be read at `&FB7E`, and the FDC runs at 4 MHz rather than
the datasheet's 8 MHz, so every quoted timing doubles.
