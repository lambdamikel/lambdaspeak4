# LambdaSpeak 4 aka LambdaSpeak AI

<p align="center">
  <a href="docs/images/photo-card-in-cpc464.jpg"><img src="docs/images/photo-card-in-cpc464.jpg" height="300" alt="The LambdaSpeak AI card plugged into a Schneider CPC 464, its LED bar lit and MIDI cables plugged in"></a>
  <a href="docs/images/photo-cpc464-lisp.jpg"><img src="docs/images/photo-cpc464-lisp.jpg" height="300" alt="A Schneider CPC 464 with the card, booting with Parados and the LambdaSpeak AI ROM straight into CPC Lisp 1.2.1"></a>
  <br>
  <a href="docs/images/photo-card-front.jpg"><img src="docs/images/photo-card-front.jpg" height="300" alt="The rev 3 card from the front"></a>
  <a href="docs/images/photo-card-back.jpg"><img src="docs/images/photo-card-back.jpg" height="300" alt="The back of the card, with the MP3 module and the battery-buffered clock"></a>
</p>

<p align="center"><em>The card in a Schneider CPC 464, which boots with Parados and the
LambdaSpeak AI ROM straight into CPC Lisp, all served from the card. Below,
the rev 3 board from the front, and from the back with the MP3 module and the
clock.</em></p>

**Merry Xmas 2026 from the LambdaSpeak AI Team!** [Watch the demo](https://youtu.be/X9aQMEjs74c):
snow, Pachelbel's Canon on the card's new AdLib/OPL3 sound, and DECtalk
speaking over it, on a CPC 464. It comes with
[version 1.1.0](https://github.com/lambdamikel/lambdaspeak4/releases/tag/v1.1.0).

<p align="center">
  <a href="https://youtu.be/X9aQMEjs74c"><img src="https://i.ytimg.com/vi/X9aQMEjs74c/hqdefault.jpg" alt="Video: the Merry Xmas 2026 demo on a CPC monitor, a snowy night with a Christmas tree, a cabin and a full moon"></a>
</p>

**Version 1.0:** [watch the release video](https://youtube.com/shorts/gnqoVWrBoRA).

**A revolutionary expansion card for the Amstrad / Schneider CPC.** One card
that makes the CPC speak, sing, drum, play MP3 and six-channel **PlayCity**
chiptune music, drive synths through **real MIDI IN and OUT sockets**, and
that brings its own **floppy drive with 54 discs** and its own
**eight-slot ROM board**. The drive is an emulated **Amstrad DDI-1 or Vortex**
disc interface, so it works with **every CPC**: a 464 without a drive gets
one, and a 464 with a DDI-1, a 664 or a 6128 gets a second drive beside its
real one ([Disc drive setup](#disc-drive-setup) says how, for each). Plug
it in, switch on, and it's all there, with nothing to load.

The successor of [LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3),
at about a third of its price, and **created mostly by an AI, in record
time**. Open source: firmware, ROM, tools and the board's gerbers are all
here.

**The perfect companion for [CPC Lisp](https://github.com/lambdamikel/cpc-lisp-machine-os)**,
its sister project. The card holds CPC Lisp's six ROMs and boots the CPC
straight into Lisp instead of BASIC, its flash discs carry the Lisp discs, and
Lisp's `say`, `pc-tone` and `midi-note` speak, play PlayCity and send MIDI
through the card. **It works just as well under [FutureOS](https://futureos.de)**,
TFM's operating system for the CPC: FutureOS runs from the card's own ROM
slots, with the card as its disc drive. On a 464 with
[Revaldinho's RAM card](https://github.com/revaldinho/cpc_ram_expansion)
and a real DDI-1, FutureOS uses the DDI-1 as drive A and the card's Vortex
drive as E, both at once -- all of it tested together. And CPC Lisp under
FutureOS: [CPC Lisp on a 6128 under FutureOS, with the card as its Vortex drive](https://youtu.be/s4BsQOroQUc).

**It slashes the cost.** No more hunting for a vintage
**[SP0256-AL2](https://en.wikipedia.org/wiki/General_Instrument_SP0256)** -- about
$50 today, and often counterfeit when it comes from AliExpress or eBay -- and
no MikroElektronika
**[text-to-speech click board](https://www.mikroe.com/text-to-speech-click)** for the
DECtalk voice, another $35-50. A single $14 RP2350 module does it all: it emulates the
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
  into BASIC, from the open-source
  [DECtalkMini](https://github.com/dectalk/DECtalkMini).
* **The authentic 1980s voice:** a faithful emulation of the GI
  [SP0256-AL2](https://en.wikipedia.org/wiki/General_Instrument_SP0256), as in
  Amstrad's **SSA-1** and the **DK'tronics** speech synthesiser, built on
  GmEsoft's open-source
  [SP0256 emulator](https://github.com/GmEsoft/SP0256_CTS256A-AL2).
* **Compatible out of the box** with the software made for them: Amstrad's
  **SSA-1 software disc**, the **DK'tronics speech ROM** (from one of the
  card's slots) and the DK'tronics speech software, and the speech games --
  Roland in Space, Alex Higgins' World Pool, Jump Jet and more. The card
  powers up as an SSA-1; `|DK` makes it a DK'tronics synthesiser.
* **SP0256 text-to-speech built in.** The card turns English text into
  SP0256 allophones by itself, with its own implementation of the US Naval
  Research Laboratory's letter-to-sound rules (Elovitz et al., 1976). So the
  authentic 1980s voice speaks any text with no SSA-1 or DK'tronics driver
  software at all: `|SPO,@a$` says it, and `|PHON` hands back the allophones.
* **LambdaSpeak 3 compatible:** its programs, and TFM's LambdaSpeak III ROM,
  run unchanged.
* **A screen reader**, `|SPSCREEN`, that gives speech to programs never written
  for it.

**Sound and music**

* **[PlayCity](https://www.cpcwiki.eu/index.php/PlayCity) emulation:** six
  extra AY sound channels, for the CPC's six-channel chiptunes and demos.
* **AdLib / OPL3:** Yamaha's FM sound chips, 18 channels, at `&FFC4`-`&FFC7`,
  mixed with everything else the card plays, so DECtalk can speak over the
  music. The FM code is from WacKEDmaN's
  [Ultraboost](https://github.com/WacKEDmaN/Ultraboost), after Aaron Giles's
  [ymfm](https://github.com/aaronsgiles/ymfm): [`docs/adlib.md`](docs/adlib.md).
* **[Amdrum](https://www.cpcwiki.eu/index.php/Amdrum) emulation**, for the
  original Amdrum software and its kits.
* **MP3 playback** from an SD card (optional module), mixed into the CPC's
  own sound and a line out.

**LambdaDrum Ultra-Def: an eight-voice drum machine and sampler**

* **Ultra-Def sound.** LambdaSpeak 3's drums were Hi-Def; these go further.
  **Eight voices at once**, mixed at 22 kHz with interpolation between
  samples, so a kit recorded at 16 kHz keeps its full bandwidth, hi-hats and
  cymbals included, and pitch can be set to a few hundredths of a cent.
* **Three ways to play:** LambdaSpeak 3's own drum modes, exactly as they
  were, so its software runs unchanged; rate mode, any sample rate you ask
  for; and note mode, samples pitched to a note with a velocity, like a
  sampler keyboard.
* **The real Boss DR-660 kit:** its twelve original voices at the full 16 kHz,
  every one intact, or the lighter 11 kHz set. The loader puts a kit into the
  card's 128 KB sample store, where it stays through power cycles.
* **From BASIC and beyond:** the LambdaDrum drum computer and a 16-step
  sequencer on the demo disc, `|HIT` for single drums, `|PCMUP` to load your
  own samples, `|PIANO` to play them polyphonically on the CPC's keyboard --
  and a keyboard on MIDI IN plays them too.

**A real MIDI interface**

* **Two genuine 5-pin DIN sockets on the card, MIDI IN and MIDI OUT**, with
  the opto-isolated input the MIDI standard calls for. Plug a synth or a
  keyboard straight in with ordinary MIDI cables: no adapter, no breakout
  box, not just a serial header.
* **An [Ultimate MIDI Card](https://github.com/lambdamikel/BluePillCPC)**
  for the software made for it, such as
  [TRACKER](https://github.com/lambdamikel/BluePillCPC/tree/main/cpc/tracker),
  a six-track MIDI step sequencer, and
  [CPC Tab Composer 2.0](https://github.com/lambdamikel/tab-composer-cpc),
  the Z80 rewrite of Michael's 1986 guitar tablature composer, and
  LambdaSpeak 3's serial MIDI mode as well.
* **MIDI from BASIC:** `|MIDINOTE`, `|MIDIPROG` and `|MIDICC` send notes,
  instruments and controllers; `|MIDIPIANO` turns the CPC's keyboard into a
  MIDI keyboard. MIDI IN reaches BASIC too, and incoming notes can play the
  card's drum sampler.

**A floppy drive on the card**

* **A faithful emulation of the CPC's µPD765A floppy disc controller** -- not
  a patched DOS -- so **copy-protected originals and custom loaders work**,
  down to Batman Forever's 80-track one-disc version.
* **54 rewritable discs** in the card's flash, switched from BASIC.
* **Any `.dsk` onto a real disc:** on a 664, a 6128, or a 464 with a DDI-1,
  `|DSKCOPY` (or `DSKCOPY` on the Vortex demo disc) copies the disc in the
  card's drive onto a real 3" disc in the machine's own drive, track by track
  and in any format -- no PC floppy drive, no Gotek
  ([`disk/README.md`](disk/README.md#dskcopy-a-disc-image-onto-a-real-disc)).
* **A DDI-1 or a Vortex drive, so it suits every CPC:**
  * a **464 without a disc drive** gets either an Amstrad **DDI-1** (with
    AMSDOS or Parados) or a **Vortex** F1-S/D drive (with VDOS), switched
    with `|DDI1` and `|VORTEX`;
  * a **464 with a DDI-1**, a **664** and a **6128** keep their own drive and
    get the card as a **second, Vortex drive** beside it, for VDOS or
    FutureOS. The card works together with the real drive. (On the 664 and
    6128 the card's drive takes its disc from the PC, in the Vortex format
    for VDOS; the 54-disc library is in the card's 464 firmware only.)

  Proven so far: both kinds on a 464; the card as a second drive beside a
  **6128's** own drive, as FutureOS's drive E and as VDOS 2.11's Vortex drive,
  and beside a **664's** own 3" drive under VDOS 2.11 (the first rev 3 card,
  2026-11-28); and a real DDI-1 beside the card's Vortex drive,
  used one at a time under BASIC and switched with `|ROMNUM` and a reset,
  while FutureOS drives both at once, as A and E (tested on a 464 with the
  first rev 3 card). How to set it up for your CPC: [Disc drive
  setup](#disc-drive-setup), below.

**A ROM board on the card**

* **Eight rewritable 16 KB ROM slots**, filled over USB in about a second,
  or from the CPC itself with `|ROMUP`.
* **CPC Lisp boots straight from the card's ROMs**, instead of BASIC, and
  FutureOS runs from them too.
* **Its own expansion ROM, the LambdaSpeak AI ROM, with 76 RSX commands**
  for everything the card does. Type `|LSAIHELP` (or LambdaSpeak 3's
  `|LSHELP`) for the list; [`docs/rsx-commands.md`](docs/rsx-commands.md)
  explains each one.
* **The [vector head](https://github.com/lambdamikel/animated-speaking-cpc-vector-head)**,
  a demo ROM: a 1985 wireframe head, animated in real time, that speaks
  whatever you type with its lips, jaw and eyes moving on the allophones.
  Put it in a slot with the loader, then type `|VH`.

<p align="center"><a href="https://github.com/lambdamikel/animated-speaking-cpc-vector-head"><img src="docs/images/vector-head.png" width="480" alt="The vector head speaking: THIS IS THE VECTOR HEAD, with its allophones"></a><br>
<em>The vector head, mid-sentence. Its own project:
<a href="https://github.com/lambdamikel/animated-speaking-cpc-vector-head">animated-speaking-cpc-vector-head</a>.</em></p>

**The clock**

* **A battery-buffered real-time clock with a thermometer**, on the optional
  ZS-042 module. It keeps the time while the CPC is off, and the card says it
  when it starts up.
* **The CPC can ask for it:** `|SAYTIME`, `|SAYDATE` and `|SAYTEMP` speak the
  time, the date and the temperature; `|TIME` and `|DATE` read them into BASIC,
  `|SETTIME` and `|SETDATE` set them; `|BIGCLOCK` fills the screen with the time
  in big digits, Michael's own from 1987. FutureOS's desktop clock reads it
  too.

**The LED bar: a light show and a VU meter**

* **Ten segments that show what the card is doing.** The five on the left
  show the mode; the five on the right are a level meter with a falling peak,
  driven by everything the card plays -- speech, drums, PlayCity, Amdrum, and
  in MIDI mode the velocity of every note going out or coming in. A
  mesmerizing light show to music.
* **Yours to program:** `|LED,n` puts any byte on the bar, and `|LSECHO`
  turns it into a live display of every byte your program sends, for light
  effects in time with your own music. Pull the bar out, and its socket is
  an 8-bit, 3.3 V output port for your own hardware.
* **Two activity lights, READ and WRITE,** for every access to the card. They
  are the floppy drive's light too, and while a disc loads the bar shows the
  data streaming past.

**And** serial and I²C headers, and USB for everything. Deliberately no
Wi-Fi: a USB cable will still work in twenty years.

## Created mostly by an AI, in record time

**To the best of our knowledge, LambdaSpeak AI is the first piece of hardware
for the Amstrad CPC that was created mostly by an AI.** Its elder sibling,
[Perfect Paul \]\[](https://github.com/lambdamikel/perfect-paul-ii), a DECtalk
speech card for the Apple II, was made the same way, by the same team -- and
was, again to the best of our knowledge, the first expansion card for any
retro computer created mostly by an AI.

[Claude Code](https://claude.com/claude-code), Anthropic's AI coding agent,
did most of the work. It designed the electronics: the netlist, a Python file
that is the one authority on what connects to what, and the schematic
generated from it rather than drawn. It checked Michael's PCB layout against
them before the boards were ordered: KiCad's own netlist compared with it node
for node, all 132 nets; every one of the 420 pads checked for its net; ERC and
DRC clean. Those integrity checks are what let a board go to the fab with
confidence. And it wrote the firmware -- a PIO bus interface that answers
inside a Z80 cycle, the SP0256 and floppy controller emulations, DECtalk on
the RP2350's second core, the ROM board, the sampler -- plus a 4,000-line Z80
expansion ROM, the host tools, the demo programs and these docs. About 31,500
lines of code.

It also worked on the real hardware, through the card's USB cable, with full
control over it: it flashed each firmware build itself, read the card's
console, and built its own diagnostics into the firmware -- bus traces, an
execution trace that reads the Z80's program counter out of the card's DMA
chain, a hang recorder. Together with MAME driven by Lua probes on the CPC
side, and host-side simulators of the floppy controller, that is how the hard
ones were found: races measured in microseconds, like the 4 µs status read in
Roland in Space that took five attempts to get right, reads the card served
too late, a disc loader stuck in a loop, FutureOS hanging only after a few
directory listings. Much of it was delicate analysis that no amount of reading
the code would have found.

**Michael Wessel**, who created LambdaSpeak 1 to 3, did the rest -- the part
no AI could:

* **set the goals:** a LambdaSpeak 3 successor at a fraction of the cost,
  and then each next step, from ROM emulation to PlayCity and the floppy
  drive;
* **asked for the features**, again and again *"can it also do this?"*:
  `|PIANO` across the whole keyboard, the screen reader, the clock in his own
  1987 digits;
* **designed and laid out the PCB:** its shape, the placement, the look;
* **built the cards:** ordered the boards, soldered them, and brought each one
  up on the bench;
* **tested every step on real CPCs**, with real games, discs and peripherals,
  as a deliberately critical tester -- and heard what didn't sound right, like
  the Ghostbusters sample playing an octave too high.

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
| 2026-12-24 | version 1.1.0: AdLib / OPL3 sound, and a Christmas demo ([video](https://youtu.be/X9aQMEjs74c)) |

## Why a LambdaSpeak 4: LambdaSpeak 3 today

[LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3), from 2018, is
the card this one replaces: speech, PCM drums, MP3, a clock and serial for the
CPC. It still works well, but building one today is another matter:

* **Parts that are gone.** The authentic SSA-1 and DK'tronics voice needs a
  real **SP0256-AL2**, long out of production. A good one costs
  about $50 now, more than a whole LambdaSpeak 4, and many of those sold on
  AliExpress and eBay are fakes. The DECtalk voice comes from an **Epson
  S1V30120** on MikroElektronika's
  [Text to Speech click](https://www.mikroe.com/text-to-speech-click) board, another
  $35-50.
* **Complexity.** Five big chips -- an ATmega644P, an XC9572 CPLD in a
  PLCC-84 socket with its JTAG header and its own toolchain, a 128 KB EEPROM,
  the SP0256 and the Epson board -- all doing what one RP2350 does now.
* **Cost.** About $133 to build today, against about $45.
* **What it can't do.** No ROM board, no floppy drive, no PlayCity.

LambdaSpeak 4 keeps everything LambdaSpeak 3 did -- its programs and its ROM
run unchanged -- and does far more, with a fraction of the hardware:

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

LambdaSpeak AI also has a card on the author's homepage, next to the other
hardware projects:
[michael-wessel.info/hardware.html#lambdaspeak-ai](https://www.michael-wessel.info/hardware.html#lambdaspeak-ai).

The build logs are on Hackaday.io:
[LambdaSpeak 4, aka LambdaSpeak AI](https://hackaday.io/project/206813-lambdaspeak-4-aka-lambdaspeak-ai).
The making-of videos are in one playlist,
[RetroChallenge 2026/10 — The Making of LambdaSpeak AI](https://www.youtube.com/playlist?list=PLa1DevUxKDmU).
Here they all are in the order they came out, and the Christmas demo after them:

| | |
|---|---|
| [Halftime update: LambdaSpeak AI is up and running](https://youtu.be/C0OppRmCkzM) | 2026-10-16. First light: the prototype speaking in a CPC 464 |
| [ROM emulation working](https://youtu.be/CLFQ912dkPQ) | 2026-10-18. The card serving expansion ROMs to the CPC from its own flash ([`docs/rom-emulation.md`](docs/rom-emulation.md)) |
| [Almost feature complete](https://youtu.be/gdPqB-ifA6c) | 2026-10-22. The speech and sound card, a week before the RetroChallenge deadline |
| [The Halloween Ghostbusters piano -- the RetroChallenge final update](https://youtu.be/47bMKX4lLx4) | 2026-10-29. The sampler, the screen reader and the self-reflashing ROM board ([`docs/hackaday-final-log.md`](docs/hackaday-final-log.md)) |
| [A breakthrough: PlayCity emulation](https://youtu.be/MEFUrOFwrFc) | 2026-11-02. The PlayCity feature test -- the RSXs, the clock, six channels, two BASIC demos |
| [PlayCity: ReSeT #10, six-channel sound](https://youtu.be/uOQfZ--aUxk) | 2026-11-02. Karbofos/TotO/SyX's music disc, on a 464 with Revaldinho's RAM expansion |
| [Floppy disk emulation](https://youtu.be/x6TQu6EnhNo) | 2026-11-04. All your discs in rewritable flash on the card: the drive and the flash disc library ([`docs/disc-emulation.md`](docs/disc-emulation.md)) |
| [LambdaSpeak AI with the CPC 6128 -- works!](https://youtu.be/BUJfYy5Dpf0) | 2026-11-06. The 664/6128 build on a 6128 |
| [LambdaSpeak AI version 1.0 released!](https://youtube.com/shorts/gnqoVWrBoRA) | 2026-11-27. The rev 3 board: built, tested and released |
| [Merry Xmas 2026 from the LambdaSpeak AI Team!](https://youtu.be/X9aQMEjs74c) | 2026-12-24. The Christmas demo on a CPC 464: the Canon on the OPL3, with DECtalk ([`docs/adlib.md`](docs/adlib.md)) |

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
  can't be passed around as a binary. *Getting started*, below, goes through
  it.

## Getting started, step by step (Linux)

These steps are for Linux (they were written on Ubuntu). The card itself
doesn't care what the PC runs, but the tools here were made and tested on
Linux.

> [!IMPORTANT]
> **The card's firmware depends on your CPC model.** There are two builds:
> one for the **CPC 464**, and one for the **CPC 664 and 6128**, which have a
> disc drive of their own. Build and flash the one for your machine **before**
> you plug the card in, and flash again whenever the card moves to the other
> kind of CPC. The 464 firmware in a 664 or 6128 fights the machine's own disc
> controller for the data bus.
>
> | your CPC | the card's firmware | build it with | flash it with |
> |---|---|---|---|
> | **464** | the 464 build (the default) | `cmake -S firmware -B firmware/build ...` | `./tools/flash.sh` |
> | **664 or 6128** | the 664/6128 build | the same, plus `-DCPC_664_6128=ON`, into `firmware/build-6128` | `./tools/flash.sh firmware/build-6128/lambdaspeak4.uf2` |

### 1. Build the firmware

Install the tools once:

    sudo apt install git cmake build-essential pkg-config libusb-1.0-0-dev \
        gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib \
        python3-tk python3-serial picocom

Then fetch the three source trees -- the Pico SDK, DECtalk and this
repository -- side by side, and build:

    git clone -b 2.3.0 https://github.com/raspberrypi/pico-sdk
    git -C pico-sdk submodule update --init
    export PICO_SDK_PATH=$PWD/pico-sdk

    git clone https://github.com/dectalk/DECtalkMini
    git clone https://github.com/lambdamikel/lambdaspeak4
    cd lambdaspeak4

    cmake -S firmware -B firmware/build -DDECTALKMINI_PATH=$PWD/../DECtalkMini
    cmake --build firmware/build -j4

The result is `firmware/build/lambdaspeak4.uf2`, the firmware for a **CPC
464**. **For a 664 or 6128, build the other one** -- the same command with
`-DCPC_664_6128=ON`, into its own directory:

    cmake -S firmware -B firmware/build-6128 -DDECTALKMINI_PATH=$PWD/../DECtalkMini \
          -DCPC_664_6128=ON
    cmake --build firmware/build-6128 -j4

That gives `firmware/build-6128/lambdaspeak4.uf2`
([`docs/firmware.md`](docs/firmware.md) has the details, and
[`docs/two-firmwares.md`](docs/two-firmwares.md) why there are two). The first build also fetches and builds `picotool`, so it takes a few
minutes and needs the internet.

### 2. Flash it onto the card

Flash the card on the bench or with the CPC switched off.

**The first time**, hold the card's **BOOTSEL** button (`SW4`) while you plug
in the USB cable. The card appears on the PC as a USB drive called `RP2350`.
Copy `lambdaspeak4.uf2` onto it; the card restarts at once and greets you
on its line out. (A brand-new Waveshare module comes with a test program that
should not run on the card, so do this the moment it is soldered in.
[`docs/bring-up.md`](docs/bring-up.md) has more on that.)

**Every time after that**, no button is needed. From the `lambdaspeak4`
directory:

    ./tools/flash.sh                                         # the 464 build
    ./tools/flash.sh firmware/build-6128/lambdaspeak4.uf2    # the 664/6128 build

It tells the running firmware to restart into BOOTSEL, waits for the
`RP2350` drive and copies the file. If more than one board is plugged in,
say which: `PORT=/dev/ttyACM1 ./tools/flash.sh`.

### 3. Talk to the card: the USB terminal

The card has a terminal on its USB port, for checking what it is doing.
On Linux it appears as `/dev/ttyACM0`. Your user needs to be in the
`dialout` group to open it; once, then log out and back in:

    sudo usermod -aG dialout $USER

Then connect with any terminal program, for example:

    picocom /dev/ttyACM0          # quit with Ctrl-A, then Ctrl-X

The baud rate doesn't matter, it's USB, **except 1200, which restarts the
card into BOOTSEL**; that is how `flash.sh` works, so don't pick 1200 by
accident. `minicom -D /dev/ttyACM0` and `screen /dev/ttyACM0` work too.

**Commands are single keys, with no Enter.** The useful ones:

| key | |
|---|---|
| `h` | self-test of the speech modes (wait 10 seconds after the card starts) |
| `w` | say a test sentence through DECtalk |
| `C` | play a PlayCity tune |
| `n` | the eight ROM slots and their ROM numbers |
| `LL` | the flash disc library, and the disc in the drive |
| `T` | the clock and its thermometer |
| `M` | the PSRAM, which should say 8 MB |
| `S`, `X` | the MP3 module: play track 1, stop |
| `d` | what the card sees on the CPC's bus |
| `GO` | the card's disc drive on or off; off to use a real DDI-1 or DDI-3 on its own |
| `VX` | which port the card's drive is on: `&FB7E`, the DDI-1's (AMSDOS, Parados), or `&FBF6`, the Vortex drive's (VDOS; FutureOS's drive E). Each `VX` switches and says which; remembered. Change it with the CPC off. The card's 664/6128 firmware is always `&FBF6` -- [Disc drive setup](#disc-drive-setup) |
| `F` | the disc drive's report: its port, the disc in it, and what the CPC asked of it |
| `BL` | restart into BOOTSEL, for flashing |

Two-letter commands want both letters within a second. The full list is in
[`docs/console.md`](docs/console.md).

### 4. Fill the card with the loader

The card is filled over its USB cable, with the CPC switched off or, for
discs, even while it runs. **Close the terminal from step 3 first**: only one
program can use the card's port at a time. Then, in the `lambdaspeak4`
directory:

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
`tools/kitloader.py` ([`docs/console.md`](docs/console.md)).

### 5. Use it on the CPC

Switch the CPC off, plug the card into the expansion port (through an
edge-connector cable, or into a backplane such as a MotherX4), and switch on.
The card's own ROM greets you in BASIC, and `|LSAIHELP` lists its commands:

![The LambdaSpeak AI ROM's greeting on a CPC 464 (in MAME)](docs/images/demo-disc-boot.png)

* **The commands:** [`docs/rsx-commands.md`](docs/rsx-commands.md) lists
  every RSX, with examples to type into BASIC.
* **The disc drive and its 54 flash discs**, and how to set it up for your
  CPC -- a 464 with or without a DDI-1, a 664 or 6128: [Disc drive
  setup](#disc-drive-setup), below.
* **CPC Lisp** on the card: [cpc-lisp-machine-os](https://github.com/lambdamikel/cpc-lisp-machine-os).

## Disc drive setup

The card's drive works in every CPC, but how you set it up depends on the
machine and on what else is plugged in.

> [!IMPORTANT]
> **First, the card's firmware must match your CPC model:** the 464 build for
> a CPC 464, the 664/6128 build for a CPC 664 or 6128 -- flashed **before** the
> card goes in ([step 1](#1-build-the-firmware), [step
> 2](#2-flash-it-onto-the-card), [`docs/two-firmwares.md`](docs/two-firmwares.md)).

Then find your setup:

| your CPC | the card's firmware | what to do | then |
|---|---|---|---|
| **464, no disc interface** | **464** | Parados or AMSDOS in a card slot, then `\|DDI1,<slot>` (once; it resets the CPC) | the card is drive A: `\|LOADFLASHDISC,n`, `CAT`, `RUN"` |
| **464, no disc interface, VDOS** | **464** | VDOS 2.0 patched for the Vortex port in a slot, then `\|VORTEX,<slot>`; `\|DDI1` goes back | Vortex-format discs only |
| **464 with a real DDI-1** | **464** | once, CPC off: nothing on the card at ROM 7, patched VDOS at ROM 6, and type `VX` in the USB terminal until it says `&FBF6/&FBF7 (Vortex)` | one drive at a time: `\|ROMNUM,<VDOS slot>,255` or `,6` and a reset |
| **664 or 6128** | **664/6128** | VDOS 2.11 at ROM 6 | Vortex discs from the PC; `\|AMSDOS` for the machine's own drive |
| **FutureOS** | the one for the machine | FutureOS's ROMs in the card's slots (a 464 also needs a RAM expansion) | the card is drive A on the Amstrad port, E on the Vortex port |

Three things must agree: **the DOS at ROM 7**, **the port the card's drive is
on**, and **the disc's format** (Amstrad or Vortex). The port is `&FB7E`, the
DDI-1's, for AMSDOS and Parados, or `&FBF6`, the Vortex drive's, for VDOS --
free even with a real DDI-1 plugged in. `VX`, typed in the USB terminal
([step 3](#3-talk-to-the-card-the-usb-terminal)), switches between the two
and says where the drive now is; the card remembers it. A
DOS at 7 with the drive on the other port hangs the CPC at power-up, so on a
464 switch with `|DDI1` and `|VORTEX`, which set both, **never with
`|ROMNUM` alone** -- and never use those two with a real DDI-1 fitted. To run
a game, switch VDOS off.

On a 664, a 6128, or a 464 with a DDI-1, `|DSKCOPY` -- or `DSKCOPY` on the
Vortex demo disc -- writes any `.dsk` from the PC onto a real 3" disc in the
machine's own drive
([`disk/README.md`](disk/README.md#dskcopy-a-disc-image-onto-a-real-disc)).

Every step, and how to recover from a hang:
[`docs/disc-emulation.md`, *Which setup do you have?*](docs/disc-emulation.md#which-setup-do-you-have)

## The demo disc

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

For a 664 or 6128 under VDOS there is a second disc,
[`disk/lambdaspeak-ai-vortex.dsk`](disk/lambdaspeak-ai-vortex.dsk): 26 of the
programs in the Vortex format, and `DSKCOPY`.

## For developers

How it works, how it was built, and the design files:
[`docs/README.md`](docs/README.md).

## Known issues

The rough edges we know about, as of version 1.0 -- none of them stops the
card from doing its job:

* `|BIGCLOCK` sometimes shows the hour as 00 for a moment while the card is
  speaking.
* The demo disc's `PIANO` and `GHOST` overwrite part of the DR-660 drum kit;
  reload the kit afterwards.
* VDOS gets in the way of games and CPC Lisp, even after `|AMSDOS`: switch it
  off to run them (`|ROMNUM,<slot>,255` and a reset).
* Only one program at a time on the card's USB port: close the terminal
  before starting the loader.

**Not working yet:** FutureOS on a 664 (a black screen; BASIC and VDOS 2.11
work on it). The likely cause is the RAM card's mode: a 664 needs
Revaldinho's "full shadow" mode for FutureOS.

**Still to test:** the CPC Plus machines, and the Core2350B's second chip
set (XMC flash, AP Memory PSRAM). If you try one, we would love to hear how it
went.

The full list, with the details and how to test each:
[`docs/known-issues.md`](docs/known-issues.md).

## Reflections

This expansion card is a testament to the amazing capabilities of AI in late
2026. The human contributor in this human-machine collaboration never thought
he would witness HAL 9000-level (super)intelligence in his lifetime. This
project is a turning point for the author: both a pinnacle of immense pride,
disbelief and amazement, and a cause of worry for humanity's future.

## Licence

GPL-3, matching LambdaSpeak 3 — see [`LICENSE`](LICENSE).

**The DECtalk core is not in this repository**, and neither is TFM's RSX
ROM. [`LICENSE-NOTE.md`](LICENSE-NOTE.md) says what is here, what is not,
and why; [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
has the provenance of the vendored SP0256 core.
