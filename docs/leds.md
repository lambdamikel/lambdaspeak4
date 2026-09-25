# The LED bar

**Ten segments**, in a DIL socket.

Ten rather than eight for two reasons. Ten-segment bars are the easy size to
buy -- eight is the awkward one -- and ten is exactly enough to stop the
meter and the mode fighting over the same lights.

```
        9 8 7 6 5     4 3 2 1 0
        └───────┘     └───────┘
          mode          meter
      EPS SPO AM DK SSA1
```

The bottom five are a level meter, the top five are the mode, and **both are
on at once**. That matters most in Amdrum and LambdaDrum, where the audio
never stops: with eight shared segments the meter claimed the bar on the
first sample and the mode flashed past unread. No timers, no priority
juggling -- there is simply room for both.

## The output port

The bottom **eight** segments are also a general-purpose 8-bit output port.
Pull the bar out of its socket, put DuPont wires in, and the CPC has eight
digital lines.

| | |
|---|---|
| `&F0` + one byte | LambdaSpeak 3's: show a byte, until the next mode change |
| `&C4` echo-byte | LambdaSpeak FS's: every byte from here on, until `&FF` |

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

Five segments, thresholds about 7 dB apart, so a 35 dB window. Linear steps
would leave the bar dark until the signal was nearly clipping. The peak is
held and decays at about 30 Hz, which makes it fall back like a meter rather
than latch at the loudest thing that ever happened.

It is fed from the audio path rather than from any mode, so **everything**
drives it: LambdaDrum, Amdrum, DECtalk, Epson and the SP0256 emulation.
Amdrum is the one exception to the route, since it bypasses the mixer and
writes the PWM directly, so it feeds the meter from there.

LambdaSpeak 3 showed the incoming allophone bytes during the SP0256 modes
instead. The meter is more useful and is what runs here, on those modes too.

LambdaSpeak FS offered an Amdrum mode with its lightshow turned off, and had
a good reason: that board sampled the CPC data bus in a tight loop, so time
spent on the meter was time not spent reading samples. That trade does not
exist here -- the mixer already has each sample in a register, so the meter
costs one comparison per sample and a pin write only when the pattern
changes. No option, and no control byte spent on one.

## Electrically

`DS1`, a ten-segment bar in a DIP-20 socket on GP35–GP44, each segment
through a 330 Ω resistor (`R4`–`R13`).

**Colour is a constraint, not a preference.** A GPIO is not a 3.3 V source:
`VOH` is guaranteed only to **2.62 V** at IOVDD = 3.3 V while delivering the
selected drive current, so the pin behaves like 3.3 V behind about 170 Ω.
That is a bigger term than the series resistor, and it decides which bars
light.

| colour | Vf | 220 Ω | **330 Ω** | 470 Ω | 680 Ω |
|---|---:|---:|---:|---:|---:|
| red, DC-10EWA | 1.95 V | 3.5 mA | **2.7 mA** | 2.1 mA | 1.6 mA |
| yellow, DC-10YWA | 2.10 V | 3.1 mA | **2.4 mA** | 1.9 mA | 1.4 mA |
| green, DC-10GWA | 2.20 V | 2.8 mA | **2.2 mA** | 1.7 mA | 1.3 mA |
| blue, InGaN | ~3.2 V | 0.3 mA | **0.2 mA** | 0.2 mA | dark |

**Red, yellow, green and orange work. Blue does not**, and neither does
"pure green", which is the same InGaN chemistry at about 3.2 V forward --
above the pin's guaranteed output, with nothing left over for a resistor.
Kingbright's DC-10 bar graph family has no blue member at all, which is the
same fact approached from the other side. A blue bar would have to be driven
from +5 V through 74HCT buffers, whose TTL input thresholds accept 3.3 V, at
the cost of two more SOIC-20 packages for ten channels.

330 Ω gives 2.2–2.7 mA a segment on any workable colour. These bars are
efficient and that is bright.

**The budget.** RP2350 allows **100 mA** summed across all GPIO sourcing
(`IIOVDD_MAX`) and the same sunk — a bank limit, separate from the core
supply, so speech and drums never compete with the bar. (Forum answers give
50 mA; that is not this part.) Ten segments at 330 Ω is **27 mA**, about a
quarter, and the pins stay on the 4 mA drive setting, which `led_hw.c` sets
explicitly so it does not get raised to 12 mA by accident.

All ten genuinely can be lit at once, so that is the worst case and not a
typical one: five meter segments at full scale plus `01111` for LambdaDrum
is nine, and `&C4` with `0xFF` up is eight plus two mode lights.

**The socket matters.** `DS1` is socketed rather than soldered down because
pulling the bar out turns the bottom eight segment pins into a
general-purpose 8-bit output port — which is the whole point of `&C4`.
Ten-segment bars are also the easy size to source; eight is the awkward one.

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

LambdaSpeak 3's ten segments were VCC, SBY, LRQ, RDY, TR and those five mode
lights. Here the five mode lights carry over and the other five become the
meter: VCC is better served by a discrete power LED, and SBY and LRQ are
emulated rather than physical pins.
