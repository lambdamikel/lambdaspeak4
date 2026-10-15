# Rev 2

Started 2026-10-02, the day rev 1 went to the fab. Everything here is either
a known defect in rev 1, a decision deferred, or something that can only be
settled once a board has met a CPC.

**Rev 1 is tagged `rev1-fabricated`** (`6d308fd`). That commit holds the
gerbers that were actually ordered. When the boards arrive and something does
not match the artwork, diff against that tag and not against `main`.

**Rev 2 is tagged `rev2`** and is the current board: a substantially better
route, the J2/J3 silkscreen fix, and a revision marking. It has NOT been
fabricated. The remaining items below are for whatever comes after it, and
the most useful ones will come out of bringing rev 1 up.

Nothing in this project has ever been connected to a CPC. Everything below
that says "verify" means exactly that.

## Fix before anything else

### The J2/J3 labels — already done

`I2C - SCL SDA 3V3 GND` and `UART - TX RX 3V3 GND` overlapped by one word on
rev 1: the `D` of the first printed over the `UA` of the second. Fixed in
`1552b4f` by dropping the `I2C -` and `UART -` prefixes, which keeps the
0.8 mm height and fits. **Rev 1 boards carry the collision.** Both headers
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

**Add a 10 µF (or 100 µF) directly at `J4` pins 3 and 4.** One part, and it
decouples the noisiest thing on the board at source rather than 23 mm away.

Two honest caveats: this infers the YX5300's transient behaviour from its
200 mA rating rather than measuring it, and LambdaSpeak 3 ran the same module
from a 5 V rail without this being a reported problem. Treat it as cheap
insurance, not a known defect — and **listen for it during bring-up step 6**
before deciding how much it matters.

### Three pour islands that need a track, not a via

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

17 DRC violations remain, all cosmetic. Worth a pass when the layout is
otherwise frozen:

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

## Verify on rev 1 before changing anything

These are the things the design rests on that have never been tested:

* **The PIO bus timing.** `rom_emu.pio` asserts ROMDIS from side-set on the
  same instruction that turns the data pins around. Correct on paper.
* **ROMDIS polarity and the 2k2 pull-down.** If this is wrong the CPC does
  not boot with the card fitted.
* **`J4` pin order.** `TX RX VCC GND`, host side, derived from LambdaSpeak
  III's sources and its module photo — never measured on an LS4. This one
  was wrong once already and corrected before fabrication.
* **`J5` pin order.** `SCL SDA 3V3 GND`, same provenance.
* **The audio path** end to end: PWM → filter → `U6` → `RV1` → `J9`, and the
  CPC injection through `SW2.1` → `R18`/`RV2` → `C15` → connector pin 1.
* **The LED bar orientation.** `led_hw.c` remaps the two halves so the mode
  group reads `EPS SPO AM DK SSA1` left to right with the notch at the left.
  Verified in the disassembly, never seen lit.
* **`PICO_BOARD` is `pimoroni_pga2350`** in `firmware/build/CMakeCache.txt`,
  but the card carries a **Waveshare Core2350B**. Both are RP2350B so the
  core setup matches and the firmware addresses GPIOs explicitly, but the
  board header also sets things like `PICO_FLASH_SIZE_BYTES`. Nobody has
  checked whether the two differ. A mismatch shows up as a failed flash or a
  corrupt filesystem, not a compile error.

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

Rev 1 has 45 cm² free against the 2 cm² needed, but it is all confetti: the
largest clear rectangle is 3.5 × 62 mm and the chunkiest is 10.5 × 10.5 mm.
It is a packing problem, not an area problem. Three ways to find the space:
re-pack; mount the socket on the back as `J4` and `J5`'s modules already are;
or square off one of the 45° cut corners, the top-right triangle alone being
426 mm².

### Six more AY channels — PlayCity

Researched 2026-10-02 and written up in [`playcity.md`](playcity.md). The
short version: **rev 1 can already do this.** No hardware, no PIO, no port
conflict, no board space — PlayCity's sound ports are all writes, and the
write watcher already captures every write on the bus with its full address.

What rev 1 cannot do is PlayCity's *detection*, which works by programming
CTC channel 1 and seeing whether an NMI arrives. `/NMI` is CPC pin 36 and is
not wired. But the Arkos Tracker replayer was audited directly and **does not
detect** — it writes the reset, the clock and the registers, nothing else. So
Arkos-produced tunes play without it.

If detection turns out to matter for real software, it needs a spare GPIO
driving `/NMI` through an open-drain transistor. **`GP47` cannot be it** — it
reaches the header *through* `R11`, so removing that link disconnects it
rather than freeing it. Nor can an address line, which arrives as a '245
output. The realistic candidates are a segment of the LED bar or `GP45`.
That is a rev 2 item and `playcity.md` has the circuit. **Decide it with
evidence** — build the sound first and see what refuses.

This also bears on the Waveblaster question above: PlayCity's successor
`Play2CPC` puts an OPN3 on the same ports, so FM synthesis is reachable as a
later firmware extension rather than a socket needing 33 x 6 mm.

### `|SAYSPO` — NRL text-to-speech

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
`say_rules -x HEAD` must still read "heed" and `-x HI` "hih". A ruleset that
gets those right with the exception table off is not the NRL ruleset. The
exception table began as the 35 words measured against the 1985 engine in the
vector-head project; **17 proved unnecessary or harmful** against the full
ruleset, because that engine held a cut-down version in 5170 bytes of Z80.

**What remains is the wiring, and it is a decision rather than work.** The
engine is plain C with no platform dependency and compiles for the firmware as
it stands; nothing calls it yet. Still open, exactly as before: a firmware
command (which costs the CPC nothing and works with no ROM fitted) or TFM's
RSX ROM (which keeps the rule table in the CPC's memory). Pick the interface —
`|SAYSPO, "..."` through the existing `ls4_proto` path is the obvious shape —
and it is a call away.

## Lessons from building rev 1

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
