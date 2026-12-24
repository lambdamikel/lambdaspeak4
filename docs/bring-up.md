# Building and bringing up a card

How to build a rev 3 card, in stages: solder one group of parts, test it,
then solder the next. Each test needs only what is already on the board, so
a fault shows up in the stage that caused it, not three stages later as a
mystery. This is the order the first rev 3 card was built in, on
2026-11-27; its results are at the end.

The board itself, part by part, is [`board.md`](board.md). The gerbers, the
bill of materials and the schematic are in [`../hardware/`](../hardware/).

## What you need

* The PCB, and the parts in `hardware/lambdaspeak4-bom.csv`.
* A **Waveshare Core2350B, 8 MB PSRAM variant**. Two chip sets have shipped
  under that name, and only one is proven so far ([`board.md`](board.md),
  *Choosing the module*).
* A **micro-USB breakout** for `J10`, since the card has no USB socket of
  its own: any 5-pin micro-USB-to-DIP breakout wired `VCC D- D+ ID GND`,
  [e.g. this one](https://www.amazon.com/Pinboard-MELIFE-Interface-Adapter-Breakout/dp/B07W6T97HZ).
* Optional: a [ZS-042 clock module](https://www.amazon.com/HiLetgo-AT24C32-Arduino-Without-Battery/dp/B00LX3V7F0/) with an LIR2032 cell for `J5`, and
  a [YX5300 MP3 module](https://www.amazon.com/DORHEA-YX5300-Control-Serial-Player/dp/B09QMBNKLT/) with a micro SD card for `J4`.
* A multimeter with continuity and diode test, and a PC with the Pico SDK.
* Two firmware images, both built from this repository:
  * **the smoke test**, [`../firmware/smoke/`](../firmware/smoke/), a
    standalone bring-up tool with no DECtalk in it, for stages 0-5;
  * **the card's firmware**, `firmware/`, for stage 6 on. It builds against
    your own checkout of DECtalkMini, which is not redistributable and so
    not in this repository ([`../LICENSE-NOTE.md`](../LICENSE-NOTE.md)).

The smoke test talks over the USB serial port at any baud rate. Single keys
drive it, and `i` prints the list.

## The test script

`tools/boardtest.py` runs the parts of stages 0-6 that need no meter, and
keeps the result under the module's serial number. For a card that was
assembled in one go, as from a factory, it replaces the keys below; a card
built stage by stage still wants the stages. It needs both firmware images
built, and pyserial.

```
tools/boardtest.py --name "JLC 1"     # asks a question where eyes or ears are needed
tools/boardtest.py --auto             # asks nothing: what the PC can judge alone
tools/boardtest.py --report           # every card tested so far
```

**The meter checks before the first power-up are still yours**: `VBUS`, `VCC`
and `+3V3` to `GND`. So is SW4 (BOOTSEL) held at a new module's first
power-up.

It flashes the smoke test, checks the module's chip, flash and PSRAM, walks
the LEDs, plays the tones, sends MIDI through one cable from `J7` to `J6`,
then flashes the card's firmware and checks the greeting, the self-test, the
memory, the ROM slots and that DECtalk makes sound. The card ends up with its
own firmware on it.

**The solder joints check themselves** (smoke test `J`). `U1`-`U4` always
drive the module's bus pins, so the chip's weak internal pull cannot move
them; a pin that follows the pull is an open joint, and is named with its
GPIO, its signal and its '245 pin. `R20` and `R37` are checked the same way.
`GP29`, which only feeds an input, has to follow the pull, or the check is
worth nothing on that board. It cannot see shorts between lines, nor anything
on the CPC's side of the '245s: that is stage 7.

First run on board A (the first rev 3 card), 2026-12-23: 31 of 31 joints good,
control good. The MIDI loop has not been run with a cable yet, and no card
with an open joint has been through it.

## Stage 0: the SMD chips, the module and USB

Solder the five SMD chips first, while the board is still flat: `U1`-`U4`
(74LVC245) and `U5` (74LVC32), pin 1 to the dot on the silkscreen. Then the
module `A1`, the USB header `J10`, and `R37`.

**`J10`'s pin 1 is `VBUS`.** The silkscreen reads `GND x DP DM VBUS`; a
typical breakout is labelled `VCC D- D+ ID GND`, so its `VCC` goes on `VBUS`.
**A breakout fitted backwards shorts the host's 5 V to ground.**

**A new Core2350B is not blank.** It ships with Waveshare's GPIO test
firmware, which enumerates as a serial port and prints
`error:GPIOx connent GPIOy` over and over. On this board that test drives
GP0-GP28 one at a time into the outputs of the '245 buffers, which is a bus
fight, and its report means nothing here. **Get it into the boot ROM
straight away:** hold `SW4` (BOOTSEL) while plugging in, or, since it is an
ordinary Pico SDK program, open its serial port at 1200 baud and close it
again. In the boot ROM the module appears as the `RP2350` drive (USB ID
`2e8a:000f`).

Checks:

* **Before power:** `VBUS`, `VCC` and `+3V3` to `GND` must not read as a
  short.
* **In the boot ROM:** `U1` pin 20 reads 3.3 V, and `U1` pin 1 (`DIR`) reads
  about **2.7 V**. That is `R37` against the chip's own pull-down. 0 V means
  `R37` is missing or open, and the data bus buffer would face the CPC.
* **Copy the smoke test onto the `RP2350` drive.** It must report
  `QFN80 -- RP2350B` with `PACKAGE_SEL=0`, and 150 MHz. An
  RP2350**A** in a module marked B is the substitution that would hurt,
  because this design needs all 48 GPIO.

## Stage 1: decoupling and buttons

`C4`-`C8`, `C9`, `C11`, `C14`, `C16` (`C13` waits for `U6`); `SW1` with
`C12`; `SW3`; `SW4`. Electrolytics: the stripe is the negative lead.

* `SW1` resets the module, and the smoke test comes back in under a second.
* `SW4` held while `SW1` is pressed and released gives the boot ROM.
* `SW3` resets the CPC, so it waits for stage 7.

## Stage 2: the LEDs

`R35`, `R36` (220 Ω), `D4`, `D5`, the resistor networks `RN1` and `RN2`
(470 Ω, the dot is the common pin), the socket for `DS1`, and the bar itself.
Use a single-colour bar: some multicolour ones have a segment that does not
match the rest.

* Smoke test `b` walks one segment at a time **left to right** and names
  each one. Right to left means the bar is in its socket backwards.
* `a` blinks `D4` and `D5`, which share GP45.

## Stage 3: audio

| part | value | note |
|---|---|---|
| `R1`, `R2` | 1 kΩ | PWM low-pass |
| `C1`, `C2` | 10 nF ceramic | C0G/NP0 is best, X7R is fine |
| `C3` | 10 µF electrolytic | **`+` on the square pad**, `U6`'s side |
| `U6` + `C13` | MCP6002 in a socket, 100 nF | notch as on the silkscreen. **Or** `LK1`/`LK2` with no `U6`, **never both** |
| `RV1` | 20 kΩ trimmer | line-out level; start at mid travel |
| `R16`, `R17` | 10 kΩ | |
| `J9` | 3.5 mm jack | line out |
| `SW2` | 3-way DIP | 1: card audio into the CPC; 2: second filter pole; 3: MP3 audio into the CPC |
| `R18`, `RV2` | 4.7 kΩ, 10 kΩ trimmer | injection level into the CPC |
| `C15` | 2.2 µF or more, **non-polarised** | |
| `J8`, `R23`/`R24`, `R25`/`R26`, `C17` | jack, 22 kΩ, 10 kΩ, 2.2 µF or more NP | optional: the MP3 module's audio |

**Unpowered, with a meter on continuity:**

1. `U6` pin 8 to pin 4 must not beep (+3.3 V to ground).
2. `U6` pin 7 to ground never beeps, whatever `SW2` is set to.
3. `C2`'s right-hand lead, the one wired to `SW2`, to ground: beeps only
   with switch 2 on.
4. `U6` pin 7 to `R18`'s left-hand lead, the one wired to `SW2`: beeps only
   with switch 1 on.
5. The `R23`/`R24` junction to `C17`'s upper lead, away from `J1`: beeps
   only with switch 3 on.

A DIP switch's poles are numbered around the package (1&6, 2&5, 3&4), and
an early version of this design wired them as 1&2, which would have put
switch 1 across the buffer output. These checks catch that by meter,
because the filter's second pole is nearly inaudible.

**Powered, with an amplifier on `J9`, volume low:**

* `t` plays 1 kHz for 3 s, full scale.
* `g` steps from 100 Hz to 10 kHz. It should stay level, about 1.5-3 dB
  down at the top.
* `m` parks the output at mid-scale. Measure about **1.65 V** at `U6` pins
  3, 5, 1 and 7, and **0 V** on `C3`'s round pad.

`RV1` and `RV2` act on the card's own audio only. The MP3 module's path
from `J8` bypasses both; its level is the module's volume setting.

## Stage 4: the CPC side

| part | value | note |
|---|---|---|
| `R27`-`R34` | 100 Ω | series on D0-D7 |
| `R3` | 2.2 kΩ | `ROMDIS` pull-down |
| `D1` | 1N5817 | **band on the square pad**, at the end away from `J1` |
| `D6` | 1N5817 | **band on the square pad**, on the right: the `J1` side |
| `J1` | 2×25 right-angle shrouded box header | goes in one way only, opening over the edge |

**`J1`'s square pad is pin 2 (ground), not pin 1.** Pin 1 (SOUND) is the
outer row's pin at the end nearest `C15`.

**Unpowered:**

* `D1`'s unbanded lead to ground must not beep. That lead is `J1` pin 27,
  +5 V, and testing it there saves counting pins.
* Diode test across `D1`, then `D6`: about 0.2-0.3 V forward, open the other
  way. 0.55-0.7 V means a 1N4148 got in by mistake.
* `J1` pin 43 to ground: **2.2 kΩ** (`R3`). No other pin on `J1` reads
  that, so it also confirms you counted right.

## Stage 5: clock, MP3, MIDI and headers

| part | value | note |
|---|---|---|
| `J4` + `C18` | 1×4 header, 100 µF 10 V | the MP3 module, 5 V. `C18`'s **stripe on the round pad** |
| `R21`, `R22` | 6.8 kΩ, 10 kΩ | the divider for the MP3 module's TX. **Not swapped**, or the highs fall below what GP31 reads |
| `J5` | 1×4 header | the ZS-042 clock module. Clip its `32K` and `SQW` pins off |
| `J2`, `J3`, `J11` | headers | UART, I2C and SWD breakouts, all optional |
| `J7`, `R14`, `R15` | MIDI DIN, 220 Ω, 220 Ω | MIDI out |
| `J6`, `OK1`, `R19`, `R20`, `D2`, `C10` | MIDI DIN, 6N137 in a socket, 220 Ω, 1 kΩ, 1N4148, 100 nF | MIDI in. `D2`'s band toward `OK1` |

With the smoke test (unplug USB before plugging modules in):

* `c` scans I2C: the ZS-042 answers at `0x68` (the DS3231) and `0x57` (its
  EEPROM). `d` reads the clock. `k` followed by seven BCD bytes sets it (ss
  mm hh dow dd mo yy, Monday = 1).
* `y` probes the MP3 module: GP31 idles high once it is powered. `j` plays
  track 1, and you hear it on `J9` through `J8`. The module never answers a
  command, so listen.
* `z` plays a C major scale on MIDI channel 1 out of `J7`.
* `Z` listens on `J6` for 10 s and prints what arrives. Play something on a
  MIDI keyboard during the 10 s, not before.

## Stage 6: the card's firmware

Flash it like the smoke test, or with `tools/flash.sh`, which sends the
1200-baud reset itself ([`firmware.md`](firmware.md)). Then:

* The **greeting** is the first audio check: DECtalk sings, the SP0256 says
  it again, the time is spoken if the clock is fitted, then a gong. Without
  a clock it goes straight to the gong; that is not a hang.
* `h` on the console is the self-test. Wait about 10 s after boot, or it
  refuses because the greeting is still busy.
* `M` reports the PSRAM: **8 MB**, read-ID `5d 53`.
* `n` lists the eight ROM slots, all empty on new flash.
* `T` reads the clock and its temperature.

## Stage 7: in the CPC 464

**The CPC is off** whenever the card goes in or out, and whenever anything
is written to the card's flash.

1. BASIC comes up. With empty ROM slots there is no LambdaSpeak line in
   the boot messages yet.
2. `PRINT INP(&FBEE)` prints **191** (`&BF`), the idle status a real SSA-1
   gives, and the READ LED blips.
3. `OUT &FBEE,27:OUT &FBEE,7:OUT &FBEE,45:OUT &FBEE,53` says "hello" on
   `J9`. With `SW2` switch 1 on it also comes out of the CPC's speaker, and
   `RV2` sets how loud, against speech rather than a tone.
4. `d` on the console shows the bus as the card sees it: nothing lost,
   nothing starved, `U4` driving, `ROMDIS` released.

## Filling the card

New flash holds no ROMs, no drum kit and no discs. With the CPC off:

* **ROMs** go in with `tools/romloader.py`: the LambdaSpeak AI ROM,
  `roms/LSAI.ROM`, at any free ROM number, and a disc ROM at 7 for the
  card's own drive. Parados is the usual one; it is not in this repository.
  [`rom-emulation.md`](rom-emulation.md) has the details.
* **The drum kit** goes in with `tools/kitloader.py` or the loader's *Drum
  kit* tab.
* **Discs** go into the 54 flash slots with `tools/dskloader.py` or the
  loader's *Flash discs* tab ([`disc-emulation.md`](disc-emulation.md)).
* **CPC Lisp**, which boots the CPC straight into Lisp, has its own
  installer in its own repository.

**A real disc interface in the same machine** (a DDI-1, a DDI-3, or a 6128's
own) owns the disc controller's ports and ROM 7. Before it goes in, switch
the card's controller off with `GO` on the console until it says `answering
reads off`, and silence any card slot at ROM 7 (`N` with the slot and 255,
or the loader's ROM tab). Otherwise both drive the data bus on the same
cycle.

## Two checks for the parts rev 3 added

* **`D6`, `ROMDIS` shared.** With a second ROM board in the machine, such
  as a DDI-3 with Parados (`GO` off, nothing on the card at 7), **both**
  boards' ROMs must work: Parados's banner and its drive, and the card's
  RSXs, e.g. `|LSAIHELP`.
* **`C18`, by ear.** Play from the MP3 module through the CPC and `J9`,
  skipping tracks, and listen for ticking or whine in time with the SD card.

Then [`evening-tests.md`](evening-tests.md) is the full regression pass.

## The first rev 3 card, 2026-11-27

Built with the first of the two Core2350B chip sets (Puya flash, `EMI7016`
PSRAM), in a CPC 464 with a Revaldinho RAM card.

| stage | result |
|---|---|
| 0, the module | the factory test was running, as above. Boot ROM, smoke test: RP2350B QFN80, chip revision 3, 150 MHz; `DIR` 2.69 V |
| 1, buttons | pass |
| 2, LEDs | pass, after swapping a multicolour bar for a single-colour one |
| 3, audio | pass: all five meter checks; the tone, the sweep and the DC levels |
| 4, CPC side | pass |
| 5, clock, MP3, MIDI | pass: clock set and read; MP3 through `J8` to `J9`; a scale on a synth; a keyboard into `J6` |
| 6, firmware | pass: the greeting, `h`, 8 MB PSRAM |
| 7, the 464 | pass: `INP(&FBEE)` 191, "hello" on `J9` and on the 464's speaker |
| `D6` | pass: a DDI-3 with Parados alongside, the card booting CPC Lisp as ROM 0 |
| `C18` | pass: smooth, no clicking, track changes included |
| regression | pass: SSA-1 and DK'tronics games and software, Amdrum, PlayCity, the demo disc, the MIDI tracker, MIDI in from BASIC, DECtalk, the vector head, CPC Lisp from ROM |

Still open (all of them, and more, in [`known-issues.md`](known-issues.md)):

* `|BIGCLOCK` sometimes shows the hour as 00 while the card is speaking,
  with the minutes and seconds right. A clock read races the speech.
* The demo disc's `PIANO` and `GHOST` store their samples in pages 140-171
  and 180-247 of the sample store, which overwrites the crash and cymbal of
  the DR-660 kit (pages 1-193). Reload the kit afterwards.
* Not yet tried on any card: the second Core2350B chip set (XMC flash, AP
  Memory PSRAM). (A 6128 passed on 2026-11-28, FutureOS, VDOS 2.11 and CP/M
  Plus; a 664 the same day, all but FutureOS.)
