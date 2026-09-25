# The LED bar

Eight segments in a DIL socket. That is LambdaSpeak FS's arrangement and the
good one: pull the bar out, put DuPont wires in the socket, and the same
eight lines are a general-purpose output port for the CPC.

Four things want the bar. In descending priority:

| | |
|---|---|
| `&C4` echo-byte | the CPC owns it outright, until `&FF` |
| `&F0` + one byte | stays up until the next mode change |
| the mode, just after changing | held for about 1.5 s |
| the level meter | while audio is playing |
| the mode | otherwise |

## Why the mode is held

One bar cannot show two things, and the naive priority -- meter whenever
there is audio, mode otherwise -- fails in exactly the modes you most want
to check. Amdrum and LambdaDrum stream audio continuously, so the meter
would claim the bar on the first sample and never give it back: `00100`
would flash past too quickly to read, and then never return.

So entering a mode holds its pattern for about 1.5 seconds before the meter
may take over. Select a mode, read it, and then watch the audio. A reset
does the same, so a card that comes up already in some mode says which.

A byte put up with `&F0` is not on a timer: it was asked for explicitly, and
the CPC may be driving the bar as an output port rather than as a display.
The next mode change releases it.

## Where each came from

**`&F0`** is LambdaSpeak 3's: one control byte, one data byte, and that byte
appears on the LED outputs. Implemented as it was.

**`&C4`** is LambdaSpeak FS's echo-byte mode, and it is the better idea --
a mode rather than a one-shot, so the CPC can drive the port continuously
without a control byte between every value. An earlier draft of this project
used `&C4` for a ROM-emulation enable, which would have collided with FS.
That enable turned out to be redundant anyway: a ROM slot with no number
assigned already answers to nothing, so `&D0 slot 255` is the off switch and
`&C4` goes back to FS's meaning.

**The level meter** is FS's "lightshow". On LambdaSpeak FS it was offered
with an off switch, and there was a real reason: that board sampled the CPC
data bus in a tight loop, so time spent on the meter was time not spent
reading samples, and the Amdrum modes traded one against the other.

That trade does not exist here. The mixer already has each sample in a
register, so the meter costs one comparison per sample and a write only when
the pattern changes. There is no option to turn it off and no control byte
spent on one.

It runs on whatever is playing, because it is fed from the audio path rather
than from any particular mode: **LambdaDrum, Amdrum, DECtalk, Epson and the
SP0256 emulation all drive it.** Amdrum is the one exception to the route,
since it bypasses the mixer and writes the PWM directly -- it feeds the meter
from there instead.

## The meter itself

A bar graph, not a bit pattern: n segments lit for the current peak. The
thresholds are 6 dB apart rather than linear, because eight linear steps
would sit dark until the signal was nearly clipping.

The peak is held and decays at about 30 Hz, which is what makes the bar fall
back like a meter instead of latching at the loudest thing that ever
happened.

## The mode patterns

Five of the eight segments show the mode, in LambdaSpeak 3's own encoding --
`EPS SPO AM DK SSA1`, straight from its `leds.txt` -- so the bar reads the
same on both boards.

| Pattern | Mode |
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

LambdaSpeak 3 also has VCC, SBY, LRQ, RDY and TR on a ten-segment bar, with
the SP0256's own standby and load-request pins wired to two of them. Those
are emulated here rather than physical, so they are not on the bar; the five
mode bits are what carries over.
