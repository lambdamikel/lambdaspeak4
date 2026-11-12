# The LED bar

**Ten segments**, in a DIL socket.

Ten rather than eight for two reasons. Ten-segment bars are the easy size to
buy -- eight is the awkward one -- and ten is exactly enough to stop the
meter and the mode fighting over the same lights.

```
   bit  9 8 7 6 5     4 3 2 1 0
        └───────┘     └───────┘
          mode          meter
      EPS SPO AM DK SSA1
```

That is the **logical** order the firmware works in. **On the board the pins
run the other way**, because the bar sits notch-left -- the same way round as
every other socketed part here, which is what stops one going in backwards:

```
   GP35 GP36 GP37 GP38 GP39   GP40 GP41 GP42 GP43 GP44
   EPS  SPO  AM   DK   SSA1    L0   L1   L2   L3   L4
   |<-------- MODE -------->| |<------- LEVEL ------->|
  notch                                      louder ->
```

`firmware/led_hw.c` does that remap and is the only place that knows about
it; `ls4_leds.c`, the mode table and the host harness all stay logical. The
mode bits are reversed as well as moved, so **the five left-hand lights read
left to right as the pattern table below writes them** -- `*..**` on the bar
is `10011`, Epson. The meter then grows rightwards, away from the mode group.

The bottom five are a level meter, the top five are the mode, and **both are
on at once**. That matters most in Amdrum and LambdaDrum, where the audio
never stops: with eight shared segments the meter claimed the bar on the
first sample and the mode flashed past unread. No timers, no priority
juggling -- there is simply room for both.

## The two port-activity lights

Separate from the bar: **two 5 mm LEDs, `D4` READ and `D5` WRITE**, which
light when the CPC touches one of this card's I/O ports.

They are **not** wired to `/IORQ`. A raw `/IORQ` light would be on
permanently — the CPC scans the keyboard through the PPI and drives the CRTC
and the gate array constantly, so it would carry no information at all. What
these show is *decoded* activity, which the firmware knows for nothing: it is
the thing answering those cycles.

The stretch to something an eye can see is firmware too. A port access is
microseconds; the firmware sets a deadline and releases the pin about 100 ms
later. **No monostable, no RC, no extra part.**

**They are also the emulated drive's light.** While the card is the disc
drive, `D4` READ lights as a sector comes off the disc and `D5` WRITE as one
goes on, a FORMAT counting as a write (`cpc_bus_disc_act()`). The bar joins in:
the bytes going past show on its bottom eight segments, as an `&F0` byte would,
with the top two mode lights kept -- except in echo-byte mode, where the bar is
the CPC's output port and a sector going past must not drive what is wired to it.

### Two LEDs on one pin

There was exactly one GPIO left — `GP45` — and two things to show. Three pin
states carry both, because **two LEDs in series need about 3.9 V and the rail
is 3.3**, so with the pin as an input neither conducts:

```
   +3V3 ──[R35 220R]──|◀── GP45 ──▶|──[R36 220R]── GND
                       D4 READ       D5 WRITE
```

| `GP45` | |
|---|---|
| **high** | `D5` lights — a write to one of our ports |
| **low** | `D4` lights — a read |
| **input (hi-Z)** | both dark — the idle state |

220 Ω on both legs rather than borrowing `RN2`'s spare 470 Ω elements, so the
two match: about 2.8 mA sourcing and 4.1 mA sinking, against the 4 mA drive
setting.

The one compromise is that read and write cannot light *at the same time*.
They never happen at the same time anyway, and with the 100 ms stretch
back-to-back accesses alternate — if both fall inside one window you see the
later one. For an activity light that is invisible.

**This is the light to watch first at bring-up.** `cpc_bus.pio` was then the
piece that had never met real silicon -- it has run in a 464 since
mid-October 2026 -- and "is the card seeing anything at all?" is still the
first question these answer.

### Turning them off

`&D0 &45` + one byte, `0` off and anything else on; `|BUSLED,0` from the ROM.
(It was `&C5` until 2026-11-05: LambdaSpeak 3's port echo test.)

Worth having because the answer they give is the same one all the time once
the bus works. A running CPC touches `&FBEE` continuously — detection polls,
status reads, the firmware's own handshakes — so the pair flickers for as long
as the machine is on, which is a distraction on video and a nuisance on a desk
at night. The LED bar still shows the mode, so nothing is lost by it.

Off means the pin is left as an input, so both are genuinely dark rather than
dim. **`|RESET` does not bring them back** — this is a preference about the
card's own indicators, not protocol state, and a demo that resets the card
between pieces should not get the flicker back each time. A power cycle
restores the default, which is on.

**`|BUSLED,0` does not turn off the drive light.** That switch exists because
`&FBEE` is polled constantly; the drive light only moves when the disc does,
and it is the thing you want to see.

## The output port

The bottom **eight** segments are also a general-purpose 8-bit output port.
Pull the bar out of its socket, put DuPont wires in, and the CPC has eight
digital lines -- 3.3 V and unprotected, since the 470 Ω networks are on the
bar's cathode side: whatever is wired in must limit its own current.

| | |
|---|---|
| `&F0` + one byte | LambdaSpeak 3's: show a byte, until the next mode change |
| `&C4` echo-byte | LambdaSpeak FS's: every byte from here on, until `&FF` or a CPC reset |

A byte spans segments 0-7, so while one is up it borrows three of the five
mode lights. The top two survive, and a mode change takes the bar back --
except in echo-byte mode, where the CPC owns the port outright and keeps it.

`&C4` is FS's and the better of the two: a mode rather than a one-shot, so
the CPC can drive the port continuously without a control byte between every
value. An earlier draft of this project used `&C4` for a ROM-emulation
enable, which collided with FS and was redundant besides -- a ROM slot with
no number assigned already answers to nothing, so `&D0 slot 255` is the off
switch.

## The meter

Five segments, thresholds about 8 dB apart, so a 33 dB window. Linear steps
would leave the bar dark until the signal was nearly clipping. The peak is
held and decays at about 30 Hz, which makes it fall back like a meter rather
than latch at the loudest thing that ever happened.

It is fed from the audio path rather than from any mode, so **everything**
drives it: LambdaDrum, Amdrum, DECtalk, Epson, the SP0256 emulation and
PlayCity. Amdrum is one exception to the route, since it bypasses the mixer
and writes the PWM directly, so it feeds the meter from there. MIDI is the
other: the notes go out of the UART rather than through the mixer, so in
MIDI mode (`|MIDI`), and in serial mode at MIDI baud, the meter also pulses from the
velocity of each note-on going out or coming in.

LambdaSpeak 3 showed the incoming allophone bytes during the SP0256 modes
instead. The meter is more useful and is what runs here, on those modes too.

LambdaSpeak FS offered an Amdrum mode with its lightshow turned off, and had
a good reason: that board sampled the CPC data bus in a tight loop, so time
spent on the meter was time not spent reading samples. That trade does not
exist here -- the mixer already has each sample in a register, so the meter
costs one comparison per sample and a pin write only when the pattern
changes. No option, and no control byte spent on one.

## Electrically

`DS1`, a ten-segment bar in a DIP-20 socket on GP35–GP44, each segment's
cathode going to ground through a 470 Ω element of `RN1` (GP35–GP42, socket
pins 1–8) or `RN2` (GP43–GP44, pins 9–10). The resistors are on the cathode side, so the socket's anode pins are raw
GPIO with no current limit.

**Colour is a constraint, not a preference.** A GPIO is not a 3.3 V source:
`VOH` is guaranteed only to **2.62 V** at IOVDD = 3.3 V while delivering the
selected drive current, so the pin behaves like 3.3 V behind about 170 Ω.
That is a bigger term than the series resistor, and it decides which bars
light.

| colour | Vf | 220 Ω | 330 Ω | **470 Ω** | 680 Ω |
|---|---:|---:|---:|---:|---:|
| red, DC-10EWA | 1.95 V | 3.5 mA | 2.7 mA | **2.1 mA** | 1.6 mA |
| yellow, DC-10YWA | 2.10 V | 3.1 mA | 2.4 mA | **1.9 mA** | 1.4 mA |
| green, DC-10GWA | 2.20 V | 2.8 mA | 2.2 mA | **1.7 mA** | 1.3 mA |
| blue, InGaN | ~3.2 V | 0.3 mA | 0.2 mA | **0.2 mA** | dark |

**Red, yellow, green and orange work. Blue does not**, and neither does
"pure green", which is the same InGaN chemistry at about 3.2 V forward --
above the pin's guaranteed output, with nothing left over for a resistor.
Kingbright's DC-10 bar graph family has no blue member at all, which is the
same fact approached from the other side. A blue bar would have to be driven
from +5 V through 74HCT buffers, whose TTL input thresholds accept 3.3 V, at
the cost of two more SOIC-20 packages for ten channels.

470 Ω gives 1.7–2.1 mA a segment on any workable colour. These bars are
efficient and that is bright.

**The budget.** RP2350 allows **100 mA** summed across all GPIO sourcing
(`IIOVDD_MAX`) and the same sunk — a bank limit, separate from the core
supply, so speech and drums never compete with the bar. (Forum answers give
50 mA; that is not this part.) Ten segments at 470 Ω is about **21 mA**, a
fifth, and the pins stay on the 4 mA drive setting, which `led_hw.c` sets
explicitly so it does not get raised to 12 mA by accident.

All ten genuinely can be lit at once, so that is the worst case and not a
typical one: five meter segments at full scale plus `01111` for LambdaDrum
is nine, and `&C4` with `0xFF` up is eight plus two mode lights.

**The socket matters.** `DS1` is socketed rather than soldered down because
pulling the bar out turns the bottom eight segment pins into a
general-purpose 8-bit output port — which is the whole point of `&C4`.

The remap moves which socket pin carries which bit. The CPC side is
unaffected -- it writes a byte and reads a byte -- but anyone putting DuPont
wires in the empty socket needs this:

| byte bit | 7 | 6 | 5 | 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|---|---|---|---|
| **socket pin** | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |

Eight **contiguous** pins, 3 to 10. Reading pin 3 to pin 10 gives the byte as
`7 6 5 0 1 2 3 4`. Pins 1 and 2 stay with the top two mode lights, which is
what `ls4_leds_get()` keeps lit while a byte is up.

## The mode patterns

LambdaSpeak 3's own encoding, straight from its `leds.txt`, so the bar reads
the same on both boards.

| `EPS SPO AM DK SSA1` | Mode |
|---|---|
| `00000` | serial |
| `10000` | DECtalk |
| `10001` | SSA-1 emulation |
| `10010` | DK'tronics emulation |
| `10011` | Epson |
| `01001` | SSA-1 SP0 |
| `01010` | DK'tronics SP0 |
| `00100` | Amdrum |
| `01111` | LambdaDrum |
| `10000` | MIDI (`&D0 &42`) -- the fallback pattern, the same as DECtalk's |

LambdaSpeak 3's ten segments were VCC, SBY, LRQ, RDY, TR and those five mode
lights. Here the five mode lights carry over and the other five become the
meter: VCC is better served by a discrete power LED, and SBY and LRQ are
emulated rather than physical pins.
