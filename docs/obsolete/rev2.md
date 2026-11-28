# Rev 2 and rev 3

**Obsolete.** The running notes kept while rev 2 was built and rev 3 designed.
The board to build is rev 3: [`../board.md`](../board.md) and
[`../bring-up.md`](../bring-up.md). Board 1's story is in
[`board-1.md`](board-1.md).

Started 2026-10-02, the day rev 1 went to the fab, and kept since. Three
revisions, and which is which:

| rev | tag | what happened to it |
|---|---|---|
| 1 | `rev1-fabricated` (`6d308fd`) | gerbers sent to JLCPCB on 2026-10-02. **Ordered, never built.** Carries the J2/J3 silkscreen collision and no revision marking |
| 2 | `rev2` (`7b645a7`) | a better route (94 vias against 122), the J2/J3 fix, `REV 2` on the silkscreen. **Board 1 is a rev 2 PCB** -- every line of firmware so far was developed on it. (The tag's own message, written the day it was locked, still says "not fabricated"; it was fabricated after that.) |
| 3 | `rev3` (`a2ff96e`) | rev 2 with `D6` on `ROMDIS`, `R37` on `DIR` and `C18` at the MP3 module, re-placed, re-routed, `REV 3` on the silkscreen. Sent to JLCPCB on 2026-11-06; **the PCBs arrived on 2026-11-12, not yet assembled** |

"Rev 3" rather than a second rev 2 so that a board in the hand says whether
it has the `ROMDIS` diode. When the board in your hand disagrees with the
artwork, diff against its tag, not against `main`. Once rev 3 is confirmed
working, the rev 1 and rev 2 material here goes. Bringing it up:
[`rev3-bringup.md`](../bring-up.md).

Board 1 — rev 2 — has been running in a CPC 464 since 2026-10-16, with the
`ROMDIS` diode bodged in, and passed a full regression pass on 2026-11-04
(`evening-tests.md`). What it taught is below, and rev 3 is what it led to.
(This file was started before any of that, when nothing in this project had
ever been connected to a CPC.)

## Fixed in rev 3

Board 1 argued for both of these, and the `rev2` tag has neither:
`hardware/netlist.py` put `U5` pin 3 straight onto `ROMDIS_OUT`, and `GP27`
reached `U1` pin 1 with nothing else on the net. The full story of each is in
[`board.md`](../board.md).

**Status, 2026-11-06: both are on the board, as rev 3,** and so is the bulk
capacitor at `J4` (below).
`D6` (1N5817, DO-41 -- the same part and footprint as `D1`) sits between
`U5` pin 3, now net `ROMDIS_DRV`, and `ROMDIS_OUT`; `R37` (10k, DIN0207)
ties `GP27` to `+3V3`; `C18` (100 µF, 10 V, the 5 mm radial footprint of
`C3`/`C9`/`C14`) sits across `J4`'s `VBUS` and `GND`. KiCad's exported
netlist matches `netlist.py` on all 132 nets and ERC is clean.

On the board: every one of the 420 pads carries the net `lambdaspeak4.net`
gives it; DRC has 0 unconnected items and no clearance errors, leaving the 12
cosmetic silkscreen items below and 3 single-spoke thermals (`J2.4`, `A1.19`,
`A1.42`). 1564 segments and 97 vias -- 94 from Freerouting, the same as rev 2,
and three `GND` stitching vias that joined the pour islands hanging off
`J5.4`, `RN1.1` and `RN2.1`. The drill file grew by exactly those: +3 vias,
+4 holes for `R37` and `C18`, +2 for `D6`. The outline is unchanged.

### A Schottky on `ROMDIS` — proven necessary

`U5` is push-pull, so it holds the shared `ROMDIS` line **low** for as long as
the card is powered, and no other ROM card in the machine can ever assert it.
A DDI-3 running Parados lost its ROM entirely on 2026-10-16. Put a 1N5817
between `U5` pin 3 and `J1` pin 43, **anode on `U5`, cathode (the band) toward
`J1` pin 43**: `U5` can then pull the line high and never low, `R3`'s 2k2
provides the idle state, and two ROM cards or-together. It drops about 0.25 V
at the 1.4 mA `R3` draws, leaving ~3.05 V against the CPC's 2.0 V V_IH. A
Schottky, not a 1N4148, which leaves 2.70 V. The alternative is a buffer with
an output enable.

Board 1 is bodged exactly this way — the back trace from `U5` to `J1` pin 43
cut, the diode across the cut — and Parados and the card's own ROMs now
coexist.

### A 10 kΩ pull-up on `U1` pin 1 (`DIR`) — cheap insurance

The RP2350 brings its pads up with the pull-down on, so `DIR` sits low — the
card driving the Z80's data bus — from power-on until `cpc_bus_init()` runs,
and firmware cannot run before the boot ROM has loaded it. 10 kΩ from
`U1` pin 1 to pin 20, which sit directly opposite each other at the top of the
package: one resistor, no layout grief. **No symptom has been seen on board 1**
once the polarity was right, so this is hygiene rather than a fix; `R27`–`R34`
bound any contention meanwhile.

Then the silkscreen pass below. `board.md`'s *The next revision* names a third
item, the three connector pins a RAM expansion would need — a feature rather
than a fix.

## Fixed in rev 2

### The J2/J3 labels — already done

`I2C - SCL SDA 3V3 GND` and `UART - TX RX 3V3 GND` overlapped by one word on
rev 1: the `D` of the first printed over the `UA` of the second. Fixed in
`1552b4f` by dropping the `I2C -` and `UART -` prefixes, which keeps the
0.8 mm height and fits. **Rev 1's artwork carries the collision** -- no rev 1
board was built, so no board in use has it. Both headers
are still identifiable — only the junction is mush — but it is there.

Cause worth remembering: the labels were 0.6 mm, raised to 0.8 mm to clear a
`text_height` warning, and nobody checked what 33 % more width would do. A
height warning is cosmetic; overlapping labels are a visible defect. Do not
make that trade again.

### Put a revision marking on the board — done

There was **nothing** on rev 1 identifying it. Rev 2 carries `REV 2` in the
attribution block on the front silkscreen:

```
   LambdaSpeak AI  -  REV 2
   © 2026 LambdaMikel, TFM, & Claude
   https://github.com/lambdamikel/
```

It went there rather than in a corner because there is no corner left: a
search for a clear 20 x 3 mm patch on the main body, respecting pads,
footprint reference fields and existing silkscreen, returns **zero**. The
only free space is the bottom tab. Folding it into the attribution block
costs no area at all, since that line is shorter than the copyright line
beneath it.

## Left as it is on rev 3: `J6` pin 2

The MIDI IN socket's pin 2, the cable shield, goes to `GND`; the
specification leaves it open on a MIDI IN, grounding the shield at the
sender only. Harmless so far -- board 1 has shown no hum -- so rev 3 keeps
it. Rev 3 is meant to be the last revision; should there ever be another,
leave it unconnected. `board.md`, *MIDI*, has the reasoning.

## Copper and pour

### Bulk decoupling at J4, the MP3 module

The highest-priority copper change, and the only one here with a plausibly
*audible* consequence.

`J4` is the biggest transient load on the board — the YX5300 draws up to
200 mA, in bursts, as it reads the SD card and decodes. The only bulk
capacitance on the 5 V rail is `C9`, and it is **23.5 mm away**, at the far
end of a 0.4 mm track, behind `D1`'s Schottky drop:

| | |
|---|---|
| `C9` (10 µF, VBUS reservoir) ↔ `J4` | **23.50 mm** |
| `C9` ↔ `D1` | 7.71 mm |
| `C9` ↔ `A1` | 4.42 mm |

VBUS has only five nodes — `A1.3`, `C9.1`, `D1.1`, `J10.1`, `J4.3` — so the
module and the card's own regulator share one rail with a single reservoir
at the regulator's end.

If the MP3 module's current spikes pull VBUS down, they modulate the rail
feeding `A1`'s regulator, and `A1` is what generates the audio. The symptom
would be ticking or whine on the line out, correlated with SD card activity.

**Add a 10 µF (or 100 µF) directly at `J4` pins 3 and 4.** -- Done in rev 3
as `C18`, 100 µF / 10 V, about 6 mm below `J4`. One part, and it
decouples the noisiest thing on the board at source rather than 23 mm away.

Two honest caveats: this infers the YX5300's transient behaviour from its
200 mA rating rather than measuring it, and LambdaSpeak 3 ran the same module
from a 5 V rail without this being a reported problem. Treat it as cheap
insurance, not a known defect — and **listen for it during bring-up**
([`rev3-bringup.md`](../bring-up.md), step 5, *`C18`, by ear*) before
deciding how much it matters.

### Pour islands that need a track, not a via

**Rev 3:** the route and the pour are new, so the islands are too. Three
were stitched with vias (above). The one left worth a track is a 125 mm²
patch of `F.Cu` held by `A1.1`, with no plane under it on `B.Cu`; the rest
are under 31 mm². The table below is rev 2's.

| pad | island | layer |
|---|---|---|
| `C4.2` | 102 mm² | `B.Cu` |
| `RV1.3` | 12 mm² | `B.Cu` |
| `A1.28` | 68 mm² | `F.Cu` |

Each is a patch of ground pour whose only connection is through that pad's
thermal spokes. Five other such islands were fixed with stitching vias; these
three cannot be, because nowhere in them does the opposite layer also carry
plane, so a via would bridge to nothing. They want a short piece of track to
the main pour. `C4.2` is the one worth doing — 102 mm² of copper currently
hanging off a decoupling cap.

Not a defect. They are connected, and the fastest signal on this board is
full-speed USB at 12 Mbit/s against a 4 MHz bus, so a slightly fragmented
return path is not measurable. It is quality, not function.

### Two pads with one thermal spoke

`A1.10` and `A1.42` on `F.Cu` form one spoke where the zone asks for two.
A via does not fix this; it needs either more room around the pad or a
smaller `thermal_gap`. One 0.5 mm spoke carries far more than an `A1` ground
pin sees, so this is cosmetic too.

### Decide about J8 and J9's sleeve pads

`J8.S` and `J9.S` overhang the board outline by about **0.5 mm**, so the
router cuts through them. JLCPCB accepted it without comment on rev 1. If it
is deliberate — jack bodies sitting flush at the edge — leave it and stop
rediscovering it. If not, pull both jacks in by a millimetre.

## Silkscreen

12 cosmetic silkscreen items remain on rev 3, left as they were when it went
to JLCPCB on 2026-11-06:

* **8 silk-over-edge**, all footprint outlines rather than labels: `J1` ×4
  (the CPC connector, at the tab corners), `J9` ×2, `J8` ×2. They get
  trimmed by the router, which costs nothing but looks unfinished.
* **4 silk overlaps**, all in one place: `SW2`'s reference and its own
  outline rectangle colliding with the `AI` text and the lambda logo
  polygon around (151, 180–193). The logo and the DIP switch are fighting
  over the same corner.

### The back is completely bare

All 24 texts are on `F.SilkS`. The MP3 and RTC modules mount on the **back**,
and there is nothing there at all — not even reference designators. The
decision was deliberate (back labels would sit under the modules once fitted,
and the front labels are what you read while soldering the header), but it is
worth revisiting if anyone other than Michael ever builds one.

## Verified on board 1

These were the things the design rested on that had never been tested. All
of them have now met board 1 in a CPC 464; the dates and the detail are in
`board.md`'s *Bring-up order*.

* **The PIO bus timing.** Works: `&FBEE` reads back on 2026-10-16, a ROM
  runs out of the card on 2026-10-18, and `LS3.ROM`'s back-to-back 16 KB pull
  passed on 2026-10-22. One change on the way: `ROMDIS` is no longer side-set
  on the instruction that turns the data pins around, which left the
  machine's own ROM enabled at the start of every cycle. `rom_emu.pio` now
  asserts it on the first instruction of `upper` (`mov isr, y side 1`), about
  13 ns after `/ROMEN` falls.
* **ROMDIS polarity and the 2k2 pull-down.** Right — the CPC boots with the
  card fitted — but `U5` being push-pull locks out every other ROM card, and
  needed the diode in *Fixed in rev 3*.
* **`J4` pin order.** Right: the YX5300 obeys play, pause, next, previous and
  volume, and a track plays (2026-10-16). It never transmits anything, so
  nothing may wait on its answer.
* **`J5` pin order.** Right: the bus scan finds the DS3231 at `0x68` and the
  AT24C32 at `0x57`, and the clock keeps time through a power cycle
  (2026-10-16).
* **The audio path.** A 1 kHz tone comes out of `J9` clean and a stepped
  sweep holds level from 100 Hz to 10 kHz; `SW2`'s pole pairing meters right;
  and speech comes out of the 464's own speaker through `SW2.1` (2026-10-16).
* **The LED bar orientation.** Right: all ten segments walk
  `EPS SPO AM DK SSA1` left to right with the notch at the left (2026-10-16).
* **`PICO_BOARD` is still `pimoroni_pga2350`**, and it does no harm: its
  header sets `PICO_FLASH_SIZE_BYTES` to 16 MB, which is what the Core2350B
  carries, and the firmware uses flash right up to the top — the drum store,
  eight ROM slots and 54 disc slots of 256 KB.
* **PSRAM**, which was not on this list: board 1 has the 8 MB variant
  (read-ID, 2026-10-30), enabled at boot with its chip select on GP47 since
  2026-11-03, and it holds the drive's disc.

## Wanted, not yet designed

### A Waveblaster header

Researched 2026-10-02 and it is feasible. The socket is a 2 × 13 at 2.54 mm;
MIDI/80's `J5` is the reference for the pinout, and note that it leaves
**pin 18 (+12 V) and pin 22 (−12 V) unconnected** — the modules in use run
from +5 V alone, which this card has.

| what it needs | cost on this board |
|---|---|
| pin 4, MIDI TTL | **free** — tap `GP30`, already the UART TX feeding `J2`, `J4` and `R15` |
| pins 6/10/14, +5 V | free, but ~200 mA more drawn through `D1` from the CPC |
| pins 20/24, audio L/R | 0 parts if wired to `MP3_L`/`MP3_R` alongside `J8`; ~4 resistors for an independent mix |
| pin 26, reset | **no GPIO left** — tie to `nBRST` or omit |
| board space | **33 × 6 mm contiguous — the only real blocker** |

Rev 2 had 45 cm² free against the 2 cm² needed (rev 3 a little less), but it is all confetti: the
largest clear rectangle is 3.5 × 62 mm and the chunkiest is 10.5 × 10.5 mm.
It is a packing problem, not an area problem. Three ways to find the space:
re-pack; mount the socket on the back as `J4` and `J5`'s modules already are;
or square off one of the 45° cut corners, the top-right triangle alone being
426 mm².

## Wanted then, built since -- in firmware

The two below started on the wanted list and are done, with no board change.
Only PlayCity's detection (`/NMI`) is still a hardware item.

### Six more AY channels — PlayCity

Researched 2026-10-02 and written up in [`playcity.md`](../playcity.md). The
short version: **the board can already do this** -- rev 2, and so rev 3. No hardware, no PIO, no port
conflict, no board space — PlayCity's sound ports are all writes, and the
write watcher already captures every write on the bus with its full address.

What it cannot do is PlayCity's *detection*, which works by programming
CTC channel 1 and seeing whether an NMI arrives. `/NMI` is CPC pin 36 and is
not wired. But the Arkos Tracker replayer was audited directly and **does not
detect** — it writes the reset, the clock and the registers, nothing else. So
Arkos-produced tunes play without it.

If detection turns out to matter for real software, it needs a spare GPIO
driving `/NMI` through an open-drain transistor. **`GP47` cannot be it** — it
is the module's PSRAM chip select, holding the drive's disc. Nor can an address line, which arrives as a '245
output. The realistic candidates are a segment of the LED bar or `GP45`
(which drives `D4`/`D5` now). Rev 3 does not have it, and rev 3 is meant to be the last revision; `playcity.md` has the
circuit. **Decide it with evidence** — build the sound first and see what
refuses.

**Built, and playing on the 464** — `sp0256/src/playcity.c` — and on a 6128
(2026-11-06). `/NMI` is still not wired, and what has been run so far,
`ARKOSPC.DSK` and ReSeT #10 among it, plays without it.

This also bears on the Waveblaster question above: PlayCity's successor
`Play2CPC` puts an OPN3 on the same ports, so FM synthesis is reachable as a
later firmware extension rather than a socket needing 33 x 6 mm.

### `|SPO` — NRL text-to-speech — done

**The rules are written.** `sp0256/src/nrl.{c,h}` implements NRL Report 7948,
*Automatic Translation of English Text to Phonetic Codes* (Elovitz, Johnson,
McHugh and Shore, 1976) — a US Government work — written from the report's own
notation, **not** lifted from the 1985 Amstrad binary that
`animated-speaking-cpc-vector-head` extracts, which carries no licence and is
not reusable. So the licensing question that blocked this is settled.

Two stages. Letter-to-sound to ARPAbet, then ARPAbet to AL2 where the chip's
positional variants get chosen — `KK1`/`KK2`/`KK3`, `TT1`/`TT2`, the vowel+r
allophones `OR`/`AR`/`YR`/`XR`, and the pauses that make a plosive audible.
`host/say_rules` runs it with no CPC:

```
$ ./say_rules "THIS IS THE NAVY TEXT TO SPEECH"
  al2 : DH1 IH SS PA3 IH ZZ PA3 DH1 AX PA3 NN2 EY VV IY PA3 PA2 TT2 EH PA1
        KK2 SS PA1 TT1 PA3 PA2 TT2 UW2 PA3 SS PA1 PP IY PA1 CH PA5
```

It is shared verbatim with the Perfect Paul ][ Apple II card, where it is
**running on real hardware** — that card's SP0256 firmware speaks English
through these rules, and ELIZA with it. Keep the two copies identical.

Validated by the mistakes the rules are *documented* to make:
`say_rules -x HI` must still read "hih" (`h IH`). A ruleset that gets that
right with the exception table off is not the NRL ruleset. (HEAD was once
the second such check; the full ruleset reads it right on its own, which is
why it left the exception table -- `nrl.c`.) The
exception table began as the 35 words measured against the 1985 engine in the
vector-head project; **17 proved unnecessary or harmful** against the full
ruleset, because that engine held a cut-down version in 5170 bytes of Z80.

**Wired, as a firmware command**, so it costs the CPC nothing and works with
no ROM fitted: `&D0 &40 0`, the text and a carriage return speak it, and
`&D0 &41 0` hands the allophones back instead (`sp0256/src/ls4_proto.c`; they
were `&E8`/`&E9` until 2026-11-05). The card's own ROM
wraps the two as `|SPO` and `|PHON` (`rom/lsairom.asm`).

## Lessons from building board 1 (rev 2)

Things that cost real time, kept so they cost less next time. The full
workflow is in `../hardware/OPENING-THIS.md`; these are the traps.

* **`F8` reads eeschema's memory, not the file.** A KiCad left open across a
  `gen_sch.py` run pushed a two-day-old schematic onto the board, resurrecting
  a deleted `LK3` and reverting `SW2`'s pole wiring, while reporting success.
* **Freerouting opens the DSN from its own working directory.** Two copies in
  two folders cost a full routing run that re-solved the old board and
  returned an identical score to two decimal places.
* **Always `-mt 1`.** Multi-threaded optimisation left 40 sub-minimum tracks
  and 3 clearance violations; single-threaded left 6 and none.
* **Refill zones before believing DRC.** A stale fill reports clearance
  violations of exactly 0.0000 mm against copper that is not there.
* **Never interleave the stereo channels.** `R16`/`R25` (TIP) and `R17`/`R26`
  (RING) must be grouped, not nested. Nesting forces the two channels to
  cross and cost three unroutable connections across two attempts.
* **Footprint origins are not centres.** `DIN0207` has pad 1 at the origin
  and pad 2 at +7.62 mm; assuming ±3.81 put a block of resistors inside `J9`.
* **Pad clearance is not mechanical fit.** Courtyards are far larger than
  pads. Check both.
