# LambdaSpeak 4 — LambdaSpeak AI

**Version 1.0 is out:** [watch the release video](https://youtube.com/shorts/gnqoVWrBoRA).

**A revolutionary expansion card for the Amstrad / Schneider CPC.** One card
that makes the CPC speak, sing, drum, play MIDI, MP3 and six-channel
**PlayCity** chiptune music, and that brings its own **floppy drive with 54 discs** and its own
**eight-slot ROM board**. The drive is an emulated **Amstrad DDI-1 or Vortex**
disc interface, so it works with **every CPC**: a 464 without a drive gets
one, and a 464 with a DDI-1, a 664 or a 6128 gets a second drive beside its
real one. Plug it in, switch on, and it's all there, with nothing to load.

The successor of [LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3),
at about a third of its price, and **created mostly by an AI, in record
time**. Open source: firmware, ROM, tools and the board's gerbers are all
here.

**It slashes the cost.** No more hunting for a vintage **SP0256-AL2** -- about
$50 today, and often counterfeit when it comes from AliExpress or eBay -- and
no MikroElektronika **text-to-speech click board** for the DECtalk voice,
another $35-50. A single $14 RP2350 module does it all: it emulates the
SP0256, runs DECtalk in software, and replaces LambdaSpeak 3's ATmega
microcontroller, CPLD and EEPROM as well. The whole card, PCB included, comes
to **about $45**, against about $133 for LambdaSpeak 3.

**And it's easy to build yourself.** Only five chips are surface-mount, all
in SOIC packages with a comfortable 1.27 mm pin pitch that any hobbyist can
hand-solder. Everything else, the RP2350 module included, is through-hole,
and a step-by-step guide tests each stage as you go.

## What it does

**Speech**

* **Natural-sounding DECtalk** text-to-speech in nine voices, typed straight
  into BASIC.
* **The authentic 1980s voice:** a faithful emulation of the GI SP0256-AL2,
  as in Amstrad's **SSA-1** and the **DK'tronics** speech synthesiser. The
  original games and speech software talk: Roland in Space, Alex Higgins'
  World Pool, Jump Jet and more.
* **LambdaSpeak 3 compatible:** its programs, and TFM's LambdaSpeak III ROM,
  run unchanged.
* **A screen reader**, `|SPSCREEN`, that gives speech to programs never written
  for it.

**Sound and music**

* **PlayCity emulation:** six extra AY sound channels, for the CPC's
  six-channel chiptunes and demos.
* **LambdaDrum**, an eight-voice PCM sampler, playable from BASIC, and
  `|PIANO`, a polyphonic piano on the CPC's own keyboard.
* **Amdrum emulation**, for the original Amdrum software and its kits.
* **MP3 playback** from an SD card (optional module), mixed into the CPC's
  own sound and a line out.
* **MIDI IN and OUT** on standard DIN sockets, as an Ultimate MIDI Card and in
  LambdaSpeak 3's serial MIDI mode. The MIDI tracker plays GM songs from a
  464, and MIDI comes in from a keyboard.

**A floppy drive on the card**

* **A faithful emulation of the CPC's µPD765A floppy disc controller** -- not
  a patched DOS -- so **copy-protected originals and custom loaders work**,
  down to Batman Forever's 80-track one-disc version.
* **54 rewritable discs** in the card's flash, switched from BASIC.
* **A DDI-1 or a Vortex drive, so it suits every CPC:**
  * a **464 without a disc drive** gets either an Amstrad **DDI-1** (with
    AMSDOS or Parados) or a **Vortex** F1-S/D drive (with VDOS), switched
    with `|DDI1` and `|VORTEX`;
  * a **464 with a DDI-1**, a **664** and a **6128** keep their own drive and
    get the card as a **second, Vortex drive** beside it, for VDOS or
    FutureOS. The card works together with the real drive. (On the 664 and
    6128 the card's drive takes its disc from the PC; the 54-disc library is
    the 464 firmware's.)

  Proven so far: both kinds on a 464, and the card as FutureOS's Vortex drive
  beside a 6128's own drive. Still to be tried: the 664, and a 464 with a real
  DDI-1 beside the card's Vortex drive.

**A ROM board on the card**

* **Eight rewritable 16 KB ROM slots**, filled over USB in about a second,
  or from the CPC itself with `|ROMUP`.
* **CPC Lisp boots straight from the card's ROMs**, instead of BASIC, and
  FutureOS runs from them too.
* **Its own expansion ROM, with 75 RSX commands**, and a talking vector head
  that lip-syncs to what it says.

**And** a battery-buffered real-time clock with thermometer, serial and I²C
headers, and USB for everything. Deliberately no Wi-Fi: a USB cable will
still work in twenty years.

## Created mostly by an AI, in record time

**To the best of our knowledge, LambdaSpeak AI is the world's first piece of
hardware for a retro computer that was created mostly by an AI.**

[Claude Code](https://claude.com/claude-code), Anthropic's AI coding agent,
did the work: it designed the electronics (the schematic is generated from a
Python netlist, not drawn) and the board, and it wrote the firmware -- a PIO
bus interface that answers inside a Z80 cycle, the SP0256 and floppy
controller emulations, DECtalk on the RP2350's second core, the ROM board,
the sampler -- plus a 4,000-line Z80 expansion ROM, the host tools, the demo
programs and these docs. About 31,500 lines of code. Michael Wessel tested
every step on real CPCs, steered, heard what didn't sound right, and kept
asking *"can it also do this?"*

> A single experienced CPC hardware-and-software developer would have been at
> this for a year, and I think that's generous. We did it in a month.
>
> -- Michael, at the end of RetroChallenge 2026/10

| | |
|---|---|
| 2026-09-24 | first commit |
| 2026-10-02 | first PCBs ordered |
| 2026-10-16 | speaking in a CPC 464 |
| 2026-10-18 | ROM emulation |
| 2026-10-29 | RetroChallenge final update: the sampler, the screen reader, the expansion ROM |
| 2026-11-02 | PlayCity emulation |
| 2026-11-04 | floppy disc emulation |
| 2026-11-06 | running on a CPC 6128 |
| 2026-11-27 | **version 1.0**: the rev 3 board built, tested and released ([video](https://youtube.com/shorts/gnqoVWrBoRA)) |

## LambdaSpeak 3, in one chip

LambdaSpeak 4 does everything [LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3)
did, and far more, with a fraction of the hardware:

| LambdaSpeak 3 | LambdaSpeak 4 |
|---|---|
| ATmega644 + XC9572 CPLD | one **RP2350B** (48 GPIO; a Waveshare Core2350B, 16 MB flash, **8 MB PSRAM**) |
| Epson S1V30120 on a mikroBUS click board | **DECtalk Mini** on the same RP2350 |
| Optional real SP0256-AL2 | **emulated** SP0256-AL2 |
| CPLD decode + data latch | **PIO** — the CPLD disappears |
| PCM, SP0256 and Epson mixed in an op-amp | **mixed digitally**, one PWM output |
| 128 KB EEPROM sample store | **the top 128 KB of the module's flash** |
| — | **an eight-slot ROM board, a floppy drive with 54 discs, and PlayCity**, all on the same chip |

MP3 module, RTC and the UART carry over unchanged — the MP3 module is driven
through serial mode, as it was. MIDI in and out share that UART, needing only an optocoupler, a
diode and four resistors -- no breakout board.

## Videos and logs

LambdaSpeak AI was built for **[RetroChallenge 2026/10](https://www.retrochallenge.org/)**
([the entrants list](https://www.retrochallenge.org/p/entrants-list-202610.html)),
and kept going after it.

The build logs are on Hackaday.io:
[LambdaSpeak 4, aka LambdaSpeak AI](https://hackaday.io/project/206813-lambdaspeak-4-aka-lambdaspeak-ai).
The making-of videos are in one playlist,
[RetroChallenge 2026/10 — The Making of LambdaSpeak AI](https://www.youtube.com/playlist?list=PLa1DevUxKDmU).
Here they all are in the order they came out, ending with the 1.0 release:

| | |
|---|---|
| [Halftime update: LambdaSpeak AI is up and running](https://youtu.be/C0OppRmCkzM) | 2026-10-16. First light: the prototype speaking in a CPC 464 |
| [ROM emulation working](https://youtu.be/CLFQ912dkPQ) | 2026-10-18. The card serving expansion ROMs to the CPC from its own flash ([`docs/rom-emulation.md`](docs/rom-emulation.md)) |
| [Almost feature complete](https://youtu.be/gdPqB-ifA6c) | 2026-10-22. The speech and sound card, a week before the RetroChallenge deadline |
| [The Halloween Ghostbusters piano -- the RetroChallenge final update](https://youtu.be/47bMKX4lLx4) | 2026-10-29. The sampler, the screen reader and the self-reflashing ROM board ([`docs/hackaday-final-log.md`](docs/hackaday-final-log.md)) |
| [A breakthrough: PlayCity emulation](https://youtu.be/MEFUrOFwrFc) | 2026-11-02. The PlayCity feature test -- the RSXs, the clock, six channels, two BASIC demos |
| [PlayCity: ReSeT #10, six-channel sound](https://youtu.be/uOQfZ--aUxk) | 2026-11-02. Karbofos/TotO/SyX's music disc, on a 464 with Revaldhino's RAM expansion |
| [Floppy disk emulation](https://youtu.be/x6TQu6EnhNo) | 2026-11-04. All your discs in rewritable flash on the card: the drive and the flash disc library ([`docs/disc-emulation.md`](docs/disc-emulation.md)) |
| [LambdaSpeak AI with the CPC 6128 -- works!](https://youtu.be/BUJfYy5Dpf0) | 2026-11-06. The 664/6128 build on a 6128 |
| [LambdaSpeak AI version 1.0 released!](https://youtube.com/shorts/gnqoVWrBoRA) | 2026-11-27. The rev 3 board: built, tested and released |

## Build your own

Everything needed to make a card is in this repository.

* **The board:** send [`hardware/lambdaspeak4-gerbers.zip`](hardware/lambdaspeak4-gerbers.zip)
  to any PCB maker. It's an ordinary 2-layer, 1.6 mm board, 119.5 × 107.4 mm.
* **The parts:** [`hardware/lambdaspeak4-bom.csv`](hardware/lambdaspeak4-bom.csv),
  about $28 of them. Five SOIC chips are the only surface-mount parts;
  everything else is through-hole. The heart of it is a
  [**Waveshare Core2350B**](https://www.waveshare.com/core2350b.htm) with **8 MB of PSRAM**. Add a
  5-pin micro-USB-to-DIP breakout for the USB socket (any with
  `VCC D- D+ ID GND`, [e.g. this one](https://www.amazon.com/Pinboard-MELIFE-Interface-Adapter-Breakout/dp/B07W6T97HZ)), and optionally a
  [ZS-042 clock module](https://www.amazon.com/HiLetgo-AT24C32-Arduino-Without-Battery/dp/B00LX3V7F0/) with an LIR2032 cell and a
  [YX5300 MP3 module](https://www.amazon.com/DORHEA-YX5300-Control-Serial-Player/dp/B09QMBNKLT/).
* **Building it:** [`docs/bring-up.md`](docs/bring-up.md) takes you through
  it in short stages: solder a group of parts, test it, then the next, so a
  mistake shows up straight away. It needs a soldering iron and a multimeter.
* **The firmware:** you build it yourself, because the DECtalk speech core
  can't be passed around as a binary. It takes the Pico SDK, a copy of
  DECtalkMini and two commands ([`docs/firmware.md`](docs/firmware.md)).
  The CPC 664 and 6128 get a build of their own.

## Using it

Switch the CPC off, plug the card into the expansion port (through an
edge-connector cable, or into a backplane such as a MotherX4), and switch on.
The card's own ROM greets you in BASIC, and `|LSAIHELP` lists its commands:

![The LambdaSpeak AI ROM's greeting on a CPC 464 (in MAME)](docs/images/demo-disc-boot.png)

* **The commands:** [`docs/rsx-commands.md`](docs/rsx-commands.md) lists
  every RSX, with examples to type into BASIC.
* **The disc drive and its 54 flash discs:**
  [`docs/disc-emulation.md`](docs/disc-emulation.md).
* **CPC Lisp** on the card: [cpc-lisp-machine-os](https://github.com/lambdamikel/cpc-lisp-machine-os).

### The loader: ROMs, discs and drum kits from the PC

The card is filled over its USB cable, with the CPC switched off or, for
discs, even while it runs. One program does all of it:

    python3 tools/romloader.py

It needs Python 3 with Tkinter and pyserial, and finds the card on USB by
itself. In the ROM and disc tabs each change goes onto the card the moment
you make it: there is no upload button to forget.

**ROM slots.** One pulldown per slot. Pick a ROM and it is on the card in
about a second: the LambdaSpeak AI ROM, the vector head, the LambdaSpeak 3
and DK'tronics speech ROMs, AMSDOS or Parados from your own copy as the
disc ROM, or any 16 KB ROM file you have. Each slot answers to the ROM number beside it, and
*FutureOS...* installs FutureOS from its own installer disc. Reset the CPC
afterwards, since it only looks for ROMs when it starts.

![The loader's ROM slots tab](docs/images/loader-rom-slots.png)

**Flash discs.** The card's 54 disc slots. Pick a `.dsk` for a slot and it
is stored there, put any disc in the drive, save the drive's disc back after
the CPC has written to it, or copy a disc back to the PC. Bigger discs take
several slots, like Batman Forever's 80-track one-disc version here.

![The loader's Flash discs tab](docs/images/loader-flash-discs.png)

**Drum kit.** Pick a folder of samples, such as the Boss DR-660 kit from
[LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3), see where each
voice will land in the card's sample store, and upload it (CPC off).

![The loader's Drum kit tab](docs/images/loader-drum-kit.png)

There are command-line versions too, `tools/dskloader.py` and
`tools/kitloader.py`, and a USB console for looking inside the card:
[`docs/console.md`](docs/console.md).

### The demo disc

[`disk/lambdaspeak-ai.dsk`](disk/lambdaspeak-ai.dsk) has 32 BASIC
programs, one for every feature, all of them running on BASIC 1.0:

* **Speech:** `HELLO`, `SPEAK` (type anything, hear it), `DECTALK`, `EMU`
  (one word in all four speech modes), `HAL`, `SCREEN` (the screen reader),
  `REALCHIP`, `STATUS`.
* **Sound:** `PLAYCITY`, `PCSPO` and `PCDTALK` (chiptunes with speech over
  them), `PIANO` and `GHOST` (the sampler), `AMDRUM`.
* **Drums:** `DRUMMER` (the LambdaDrum drum computer), `SEQ` (a 16-step
  sequencer), `DRUM8`, `HIT`, `DRUMCHK`, `DRUMUP`.
* **MIDI:** `MIDI`, `MIDIU`, `MIDIRSX`, `MIDIIN`, `ALFEA` and `ALFSER`
  (the ALF theme on a synth).
* **The rest:** `CLOCK` and `RTC` (the talking clock), `MP3` and `MP3ASK`
  (the MP3 jukebox), `ECHO` (the LED bar), `ROMUP` (the CPC reflashes the
  card's ROMs).

![The demo disc's catalogue on a CPC 464 (in MAME)](docs/images/demo-disc-cat.png)

Put it in a flash slot with the loader and type `|LOADFLASHDISC` with the
slot's number, or copy it to a Gotek or a real disc. What each program does:
[`disk/README.md`](disk/README.md).

## For developers

How it works, how it was built, and the design files:
[`docs/README.md`](docs/README.md).

## Licence

GPL-3, matching LambdaSpeak 3 — see [`LICENSE`](LICENSE).

**The DECtalk core is not in this repository**, and neither is TFM's RSX
ROM. [`LICENSE-NOTE.md`](LICENSE-NOTE.md) says what is here, what is not,
and why; [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
has the provenance of the vendored SP0256 core.
