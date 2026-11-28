# Let the Challenge begin!

*Dated 2026-10-03 and kept as written. The boards ordered here were rev 1,
which was never built: board 1 is a rev 2 PCB, and the rev 3 boards arrived
on 2026-11-12; the first was built, tested and released as version 1.0 on
2026-11-27. ROM emulation then had four 16 KB slots (eight now), not 16 MB,
and toggling GP44/GP45 turned out not to prove an RP2350B -- the smoke test
reads the package bit instead.*

RetroChallenge 2026/10 is three days old and the boards are already at the
fab. That is either excellent planning or a sign that I am going to spend the
other twenty-eight days debugging. Probably both.

## What LambdaSpeak 4 is

LambdaSpeak 3 is a speech synthesizer, sample player, serial interface and
real-time clock for the Amstrad CPC. It does all of that with a pile of
increasingly hard-to-find silicon: an **Epson S1V30120** running DECtalk v5,
an **SP0256-AL2** for the authentic 1980s robot voice, an **ATmega644P** to
run the show, an **XC9572 CPLD** to decode the bus, and a **25LC1024 EEPROM**
for samples.

LambdaSpeak 4 replaces every one of those with a single **RP2350B** module.

| | LambdaSpeak 3, built today | LambdaSpeak 4 |
|---|---:|---:|
| board parts | $80.78 | ≈ $19 |
| off-board modules | $42.00 | $7.00 |
| PCB | $10.00 | $10.00 |
| **total** | **≈ $133** | **≈ $37** |

The difference is almost entirely five parts:

| | |
|---:|---|
| **$50** | `U4` **SP0256-AL2** — vintage, out of production. Emulated. |
| **$35** | **Epson S1V30120** TTS click board. DECtalk in firmware. |
| $7 | `U1` ATmega644P, DIP-40 |
| $6 + $2.50 | `U2` XC9572 CPLD **and its PLCC-84 socket** |
| $2.50 | `U3` 25LC1024 EEPROM |
| **≈ $103** | **replaced by one $5 module** |

A single SP0256-AL2 now costs more than an entire LambdaSpeak 4. At that
price it is not a component any more, it is a collectible — which is the
strongest argument there is for emulating it rather than socketing it.

And it is not a like-for-like comparison in the other direction either: this
card also does expansion-ROM emulation, LambdaDrum, and MIDI in *and* out.

## The division of labour

This project is an experiment in working **with** an AI rather than just
asking one for snippets, so it is worth being precise about who did what.

**Claude designed the electronics.** The schematic is not drawn — it is
*generated*. There is a Python file, `netlist.py`, that is the single
authoritative description of what connects to what, and `gen_sch.py` turns it
into a KiCad schematic with deterministic UUIDs, so regenerating never
disturbs the board. Claude wrote both, plus the symbol library, the
Core2350B and CPC-connector footprints, the firmware, and a checker,
`diff_netlist.py`, that reads KiCad's own netlist export back and compares it
to `netlist.py` node for node. It has to say **"MATCH — every net agrees"**
or something is wrong.

That paid for itself repeatedly. Three examples that would all have been
dead boards:

- The 3-way DIP switch `SW2` was wired as if poles were pins 1-2 and 3-4.
  They are numbered *around* the package — 1&6, 2&5, 3&4 — so as drawn,
  closing the first switch would have shorted the audio buffer output
  straight to ground.
- `D1`'s cathode went to a `+5V` net that reached one capacitor and nothing
  else, so the CPC's supply would have stopped at a reservoir cap and the
  card would only ever have run on USB.
- The MP3 module header was reversed. The manual lists the pins in one order
  and the module's silkscreen in another; it took a photo of LambdaSpeak 3
  and a read of its sources to settle which.

**I did the PCB layout.** All of it — placement, the octagon outline, the
silkscreen, the artwork. That is the part no generator was going to do, and
honestly the part I enjoy most.

**And we argued about it a lot**, which turned out to be the useful bit. More
on that below.

![LambdaSpeak 4, top side](../images/ls4-top.png)

## The board

Two layers, **119.4 × 107.3 mm**, 79 footprints, 131 nets, 1642 track
segments, 122 vias, and a ground pour on both sides.

Around the edges: **MIDI IN and MIDI OUT** on proper DIN sockets, a 3.5 mm
**line out**, a 3.5 mm **MP3 in**, and the CPC MX4 edge connector along the
bottom. The MP3 module and the DS3231 clock mount on the **back**, on
headers, exactly as they did on LambdaSpeak 3.

Across the top is the **ten-segment LED bar** — five segments of mode and
five of level meter, both lit at once, which matters in Amdrum and LambdaDrum
where the audio never stops and a shared bar would show you nothing. Either
side of it are two 5 mm LEDs for **port READ and WRITE activity**. Those are
not wired to `/IORQ`: on a CPC that line is busy constantly with keyboard
scanning and the CRTC, so a raw `/IORQ` light carries no information at all.
These show *decoded* activity — the card answering — and the 100 ms stretch
that makes them visible is firmware, so it costs no monostable and no extra
part.

Pull the LED bar out of its socket and the bottom eight pins become a
general-purpose 8-bit output port for the CPC. That is LambdaSpeak FS's
`&C4` echo-byte mode, and it is why `DS1` is socketed rather than soldered.

![The JLCPCB preview, front](../images/jlcpcb-front.png)

## Routing it

Freerouting did the copper, but only after the placement stopped fighting it.

The first run left four connections unroutable. Three of them were in the
line-out corner, and the reason was topological rather than spatial: the four
summing resistors were *interleaved* — RING, TIP, TIP, RING — so the two
stereo channels had to cross each other to reach the jack. Group them
instead, both TIP together and both RING together, and the crossings vanish
by construction. That corner was at **1.6 pads/cm² against a board average of
4.2**; it was never short of space, it was short of a sensible arrangement.

One connection I routed by hand, and one piece of advice I will repeat
because it cost us a full run: **always pass `-mt 1`**. Freerouting's own log
warns that multi-threaded optimisation is broken, and it is not kidding. The
multi-threaded run left 40 sub-minimum tracks and three clearance violations,
one of them **81 µm against a 200 µm rule** — below what most fabs will etch,
and completely invisible at any sane zoom. Single-threaded left six narrow
tracks, all of which widened cleanly.

Final state: **0 unconnected pads, 0 clearance violations, 0 track-width
violations, 131 of 131 nets matching the schematic.**

![The back side](../images/jlcpcb-back.png)

The ground pour is on both layers and comes out as one continuous plane per
side. It did not start that way — at one point the bottom pour was cut into
two halves of 37% each, because `A1` and the bus buffers form a vertical band
carrying 44% of all bottom-layer copper in 23% of the board's width. The top
pour was added specifically to bridge it. After the re-packing, both sides
fill as a single island and the bridge is no longer load-bearing.

## Gerbers away

Sent to JLCPCB on **2 October**, day two. Green soldermask, ENIG, 1.6 mm,
five pieces — green because this is a first spin I am going to be probing,
and you can trace a track through green soldermask with a lamp behind the
board. Black looks better and tells you nothing.

Their checker passed it without a murmur, including the two jack sleeve pads
that deliberately overhang the outline.

One thing did get through: two header labels collided. `I2C - SCL SDA 3V3
GND` and `UART - TX RX 3V3 GND` were raised from 0.6 mm to 0.8 mm to clear a
minimum-text-height warning, which made them 33% wider, and the `D` of the
first now prints on top of the `UA` of the second. Caught after ordering.
Rev 1 carries it. Both headers are still identifiable and only the junction
is mush — but it is a good lesson in trading a cosmetic warning for a visible
defect, and the fix (drop the `I2C -` and `UART -` prefixes) is already in
the repo.

## What the firmware does

All of this already exists and runs against a host test harness; none of it
has met a CPC.

- **DECtalk** speech, via DECtalkMini
- **SP0256-AL2** emulation — allophones, with the real chip's timing
- **SSA-1** and **DK'tronics** compatibility modes
- **Epson** S1V30120 mode
- **Amdrum** and **LambdaDrum** sample playback
- **Expansion ROM emulation**, up to 16 MB of flash holding ROM images
- **MIDI in and out**, including playing LambdaDrum samples from MIDI notes
  with the CPC not involved at all
- **Serial**, **I²C**, and a **DS3231** real-time clock

The CPC bus interface is RP2350 **PIO**, which is what makes the CPLD
unnecessary. A Z80 I/O cycle on a CPC gives roughly a microsecond; the read
state machine gets from `/RD` low to a byte on the bus in eleven
instructions. Plenty of margin — and it still wants a scope before anyone
trusts it.

## A nice surprise: six more AY channels, for free

While waiting for the fab I went looking for what else the card could do, and
landed on **PlayCity** — TotO's dual-YMZ294 expansion that gives the CPC six
extra sound channels.

It turns out LambdaSpeak 4 can emulate it in **firmware alone**. No hardware
change, no extra parts, no board space:

- **No port conflict.** This card answers on `&FBEE`, `&FAEE` and `&FBFE`;
  PlayCity lives at `&F880`–`&F8FF` and `&F984`/`&F988`.
- **No PIO cost.** Every PlayCity sound port is a *write*, and the bus
  interface already captures every write on the bus with its full 16-bit
  address. Recognising six more addresses is CPU-side work.
- **No interrupt.** PlayCity also carries a Z80 CTC with raster and NMI
  interrupts, and this card does not wire `/INT` or `/NMI`. That looked
  fatal, because PlayCity's published detection routines work by programming
  the CTC and waiting for an NMI. So we read Arkos Tracker 2's actual
  replayer source — and it never detects anything. It writes the reset, the
  clock, and the registers. **Arkos-produced PlayCity tunes will play.**

There is one trap worth recording: the YMZs default to 2 MHz and sound like
an **Atari ST**, not a CPC. Software reprograms CTC channel 0 to pick a clock,
and the firmware has to track that index or every tune plays in the wrong key.

That is a project for after the board works. It is written up in the repo.

## Where this goes next

Boards should arrive mid-month. The bring-up order is already written, and
the rule is that each step needs only the one before it and each has
something on the host side to check against:

```
0.  confirm the module is what it says      picotool, toggle GP44/GP45
1.  power, USB enumeration
1b. the LED bar and the activity LEDs       no CPC needed
1c. the buttons
2.  audio, against render_wav on the host
2b. the analog path: links, SW2, trimmers
3.  the CPC bus, &FBEE                      the first thing no host test can fake
3b. injection into the CPC's SOUND pin
4.  speech: SSA-1, then DECtalk
5.  LambdaDrum
6.  serial, FTDI before the MP3 module
6b. MIDI in and out
6c. the clock
7.  the ROM
```

Steps 1b, 2b and the rest got added yesterday, when it turned out the
original seven stopped at the ROM and never touched the LED bar, the buttons,
the whole analog path, MIDI or the RTC. Half the board was untested by the
test plan. That is exactly the sort of thing you want to notice *before* the
hardware lands.

## On working this way

The honest summary of three days: the AI is very good at the parts that are
bookkeeping — 131 nets, which pin goes where, does the exported netlist still
match the source — and genuinely useful at the parts that are research, like
reading the PlayCity spec and the Arkos source and working out what it means
for this board.

It is also confidently wrong on a regular basis, and the useful discipline is
that **every claim gets checked against the file rather than against
memory**. Several times during layout a problem was reported that turned out
to be the checking script, not the board: a stale board-outline polygon from
hours earlier, a pad table keyed in a way that silently dropped the second
pin of every tact switch, a KiCad 10 netlist format that writes `(net "GND")`
with no index. Each one produced a false alarm, never a false all-clear,
which is the right direction for that failure mode to point — but it is a
reminder that the output is a draft, not an oracle.

The copyright on the silkscreen reads **© 2026 LambdaMikel, TFM, & Claude**,
which feels about right.

Twenty-eight days left. Let the challenge begin!
