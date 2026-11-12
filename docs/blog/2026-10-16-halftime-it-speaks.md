# Halftime: it speaks

*Dated 2026-10-16 and kept as written. The ROM wall below came down without
moving the compare into PIO: the select is applied in the write watcher's
interrupt, and the card now serves eight ROM slots. LambdaDrum passed on
2026-10-21, and the boot greeting now reads out the time only.*

**[Video: LambdaSpeak AI, first light →](https://youtu.be/C0OppRmCkzM)**

Thirteen days ago the boards were at the fab. Today the card said hello to a
CPC 464, sang its own name, read out the date and temperature, played an MP3,
and exchanged MIDI with a microKORG.

It also has a new name. The silkscreen says **LambdaSpeak AI** now, which
given how this project is being built seemed more honest than "4".

## The day in one line

A bare PCB at breakfast, a talking CPC by midnight. One day of bring-up
cleared **nine** of the numbered steps in the test plan, leaving two:

| step | | |
|---|---|---|
| 1b | LED bar, activity LEDs | ✅ |
| 1c | buttons | ✅ |
| 2b | analog path, filter, trimmers, mixing | ✅ |
| 3 | **the CPC bus** | ✅ |
| 3b | SOUND injection | ✅ |
| 4 | **speech — SSA-1 and DECtalk** | ✅ |
| 6 | serial / MP3 | ✅ |
| 6b | MIDI in and out | ✅ |
| 6c | the clock | ✅ |
| 5 | LambdaDrum | — |
| 7 | ROM emulation | **wall hit, diagnosed** |

The moment that mattered: `PRINT INP(&FBEE)` returning **128**. That single
number is `cpc_bus.pio` catching a real Z80 I/O cycle, decoding `&FBEE` off
sixteen address lines, turning the '245 around, putting the status byte on
the bus and the Z80 reading it back — the entire job the CPLD used to do,
running in PIO. Then `OUT &FBEE,27:OUT &FBEE,7:OUT &FBEE,45:OUT &FBEE,53` —
`HH1 EH LL OW` — and the card said "hello".

## Six things that were wrong

Nothing worked first time, and the failures are the interesting part.

**1. The data buffer was pointing the wrong way.** `U1`'s A side faces the
connector, and a 74LVC245 sends A to B when `DIR` is high — so high means the
CPC drives us, and low means we drive the CPC. The PIO had it inverted, so
the card sat on the Z80's data bus continuously. The 464 showed the grey
screen of death and never reached BASIC. `U1`'s `CE` is tied to ground, so
there is no high-Z to fall back on: direction is the only control there is.

**2. The read responder could never match an address.** `in pins, 16` with
the ISR shifting **right** puts incoming data in the MSBs, leaving
`addr << 16` to be compared against a plain `0xFBEE`. Every read took the
skip branch. The write watcher uses the same setting harmlessly because it
does `in pins, 32`, where a full-width `IN` fills the register either way —
which is precisely why the two programs look consistent side by side.

**3. Four pins of `U4` were not soldered.** `/IORQ`, `/RD`, `/WR` and
`/ROMEN` never reached the Pico at all, while `/RSET` on the pin right next
to them worked perfectly. This one was found **in software**: a '245 output
beats a 50 kΩ pull, so flipping the RP2350's internal pull and watching
whether the level follows separates "nothing is driving this pin" from
"something is holding it". Five lines of C turned "the bus doesn't work"
into "`U4` pins 15 to 18" in one command, with no scope and no magnifier.

**4. The write watcher was drowning.** It triggered on `/WR`, so it caught
every memory write the Z80 did — four million of them — and sorted I/O from
memory in software afterwards. The RX FIFO is four deep and discards
silently when full, so an `OUT` to our port stood a good chance of being
thrown away in the flood. The symptom was speech that dropped the odd
allophone. Gating on `/IORQ` keeps memory cycles out entirely.

**5. `ROMDIS` was fighting the disk interface.** With the card installed, the
DDI-3's Parados ROM vanished completely — cassette-only BASIC, no banner.
`U5` is push-pull, so it does not *release* `ROMDIS`, it holds it **low** for
as long as the card is powered, and a 2.2 kΩ pull-down cannot lift a
totem-pole output. The DDI-3 could never assert the line.

The design notes had predicted this exact failure months ago, named the diode
as the fix, and consciously decided not to spend the part because *"stacking
two ROM cards is unusual."* The very first machine this card met had a DDI-3
in it. One cut and a 1N5817 later — anode on `U5`, band toward the connector
— both ROMs coexist, which is more than the board was designed to do.

**6. Every spoken word was 15 dB too quiet.** LambdaSpeak's volume runs 1–14;
DECtalk's `[:volume set]` runs 0–100. The default of 13 was being passed
straight through, so the card was asking for **13 per cent**. Measured
against the native engine that is an rms of 771 against 4572, with a peak of
4272 out of 32767 — faint, and *noisy* too, because that leaves about five
usable bits of an 8-bit PWM.

## Two silent traps on the high GPIOs

Both cost an afternoon, both fail with no error anywhere, and both are now
written into the board documentation where the next person will meet them.

**The I²C blocks cannot drive this clock.** `J5` is wired SDA to GP33 and SCL
to GP34. The RP2350 offers GP32/33 as I2C0 SDA/SCL and GP34/35 as I2C1
SDA/SCL — so the roles are exactly inverted *and* the pins belong to
different instances. The two pairs that would work are both spoken for: GP32
is AUDIO and GP35 is LED0. Reach for `hardware_i2c` and the pins simply never
move. It is bit-banged, which a 100 kHz part does not mind in the least.

**The UART is on funcsel 11.** `GPIO_FUNC_UART` on GP30/GP31 gives you
`UART0 CTS` and `RTS`. You want `GPIO_FUNC_UART_AUX`. Ask for the obvious one
and the port comes up on the flow-control lines and transmits nothing, with
no complaint from anybody.

## The boot announcement

Since the card can now do all three things, it introduces itself with all
three: **DECtalk sings the name**, the **SP0256-AL2 emulation** says the same
sentence in its own 1985 voice, and a **synthesised chime** closes it. Then
the DS3231 reads out the time, the date and the temperature.

The singing is DECtalk's phoneme notation, which carries a duration and a
pitch per phoneme. The pitch scale was *measured* rather than looked up —
render single vowels at known numbers, read the fundamental back by
autocorrelation — and it turns out to be one semitone per unit with 8 = G2,
98 Hz. So the tune is a major triad climbing through "Speak A I" and
resolving on "ready": G3 G3, C4, E4, G4, E4, C4.

That replaced three attempts at punctuating it as ordinary speech. `"A. I."`
put 1.4 seconds of sentence pause in. `"ay eye"` was read as the word *aye*,
so the card announced itself as "I I ready". Singing states every duration
outright, so there is nothing left to infer.

The chime went through three versions too. Real gong partials — 1.52, 2.76,
3.76 — sound like struck metal *and* sound ominous, because none of those
intervals belong to a chord. They are now a major triad across two octaves,
with the fifth appearing twice 0.8% apart so the two beat at about 3 Hz and
the thing shimmers.

## The wall: ROM emulation

Step 7 is where it stops, and the diagnosis is clean.

A 16 KB image loads into a slot over USB and reads back with its header
intact. The slot takes a ROM number and persists it. The CPC's ROM scan
reaches the card — the select log shows the firmware walking its ROMs
downward, `6 0 5 0 4 0 3 0 2 0 1 0 7 0`, returning to ROM 0 between probes —
and **ROM 6 is asked for, and the card matches it.**

It is simply not ready in time. `ld_rom_select()` runs in the main loop, and
that loop measures **4.43 µs a pass**. The CPC does `OUT (&DF00),6`, enables
the upper ROM and reads `&C000` within a few microseconds. Worse, the write
watcher only reports its captured word when `/WR` *rises*, so the select is
not heard until the `OUT` has already finished. The responder arms after the
header read is over, and the next select disarms it again.

**The ROM number has to be compared in PIO**, with the responder watching
`&DFxx` writes itself. That is the second half of the challenge.

One correction to our own test plan, too: `-DROM_HW_CPU_LOOP=ON`, which the
plan says to try *first*, cannot be used against a live CPC. It hands the
address to the main loop and waits for the byte to come back, against a
~250 ns Z80 read window. Following our own instructions hung the machine
solidly.

## On working this way, at halftime

The opening entry said the AI is good at bookkeeping, useful at research, and
confidently wrong on a regular basis. Two weeks on, that holds — but the
shape of the wrongness has become clearer now there is hardware to argue
with.

Today's bad calls, all delivered with confidence: that a floating `DIR` at
power-on explained the missing Parados (it did not); that `ROMDIS` reading
0 V meant the card was keeping out of the way (it meant the card was holding
the line down — the same reading means both things); that a missing READ LED
was evidence of anything (it had never been implemented); and one outright
self-inflicted bug, a gong that deadlocked the audio mixer by blocking on a
ring buffer that only the same loop could drain.

What made those cheap rather than expensive was **measurement over
argument**. Every wrong theory got eliminated by an experiment that produced
a number: compile the ROM emulation out entirely, flash an inert smoke test,
count DMA underruns, probe each mixer source separately. Each elimination was
clean, and most of them were still wrong — but wrong in a way that narrowed
things.

And the genuinely decisive moments were all human. *"How do you know it's
mute?"* caught a diagnostic reporting "no frame parsed" as "no bytes
received". *"Green is constantly on"* revealed an LED driven backwards whose
silence was being read as evidence. *"Startup sounds good, the clock sounds
worse"* **was** the volume diagnosis — the mixer was instrumented six ways
and every measurement came back clean, because nothing was wrong there.

Also worth stating plainly: the AI can read a netlist and tell you that `U4`
pins 15 to 18 are dead. It cannot solder a 77-part board, find the fault
under a magnifier, cut a track 1.6 mm from a connector pin, or bodge a diode
across the gap at the end of a thirteen-hour day.

Fifteen days left. The card speaks, sings, keeps time, plays MP3s, talks
MIDI, and shares a ROM bus with a disk system it was never designed to
coexist with. What remains is LambdaDrum, and teaching a PIO state machine to
recognise its own ROM number.
