# LambdaSpeak 4 (LambdaSpeak AI)

Modernising **[LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3)** for
the Amstrad / Schneider CPC: same capabilities, far less hardware.

In short:

| LambdaSpeak 3 | LambdaSpeak 4 |
|---|---|
| ATmega644 + XC9572 CPLD | one **RP2350B** (48 GPIO; a Waveshare Core2350B, 16 MB flash, **8 MB PSRAM**) |
| Epson S1V30120 on a mikroBUS click board | **DECtalk Mini** on the same RP2350 |
| Optional real SP0256-AL2 | **emulated** SP0256-AL2 |
| CPLD decode + data latch | **PIO** — the CPLD disappears |
| PCM, SP0256 and Epson mixed in an op-amp | **mixed digitally**, one PWM output |
| 128 KB EEPROM sample store | **the top 128 KB of the module's flash** |
| — | **ROM emulation** for the RSX ROM, on the same chip |

MP3 module, RTC and the UART carry over unchanged — the MP3 module is driven
through serial mode, as it was. MIDI in and out share that UART, needing only an optocoupler, a
diode and four resistors -- no breakout board.

## Videos and logs

The build logs are on Hackaday.io:
[LambdaSpeak 4, aka LambdaSpeak AI](https://hackaday.io/project/206813-lambdaspeak-4-aka-lambdaspeak-ai).
The videos, in order: the playlist
[RetroChallenge 2026/10 — The Making of LambdaSpeak AI](https://www.youtube.com/playlist?list=PLa1DevUxKDmU).

| | |
|---|---|
| [Halftime update: LambdaSpeak AI is up and running](https://youtu.be/C0OppRmCkzM) | First light, 2026-10-16: the prototype speaking in a CPC 464 |
| [The Halloween Ghostbusters piano -- the RetroChallenge final update](https://youtu.be/47bMKX4lLx4) | The sampler, the screen reader and the self-reflashing ROM board ([`docs/hackaday-final-log.md`](docs/hackaday-final-log.md)) |
| [A breakthrough: PlayCity emulation](https://youtu.be/MEFUrOFwrFc) | The PlayCity feature test -- the RSXs, the clock, six channels, two BASIC demos |
| [PlayCity: ReSeT #10, six-channel sound](https://youtu.be/uOQfZ--aUxk) | Karbofos/TotO/SyX's music disc, on a 464 with Revaldhino's RAM expansion |
| [LambdaSpeak AI with the CPC 6128 -- works!](https://youtu.be/BUJfYy5Dpf0) | The 664/6128 build on a 6128, 2026-11-06 |

## Documentation

**Using the card**

| | |
|---|---|
| [`docs/rsx-commands.md`](docs/rsx-commands.md) | **Every RSX the LSAI ROM adds** -- parameters, what each does, the mode it needs, the bytes it sends -- with the BASIC 1.0 rules and worked examples |
| [`rom/README.md`](rom/README.md) | The LSAI ROM itself: building it, getting it onto the card, how its getters read replies |
| [`disk/README.md`](disk/README.md) | The demo disc: every program on it, and which ones need the ROM |
| [`disk/typein/README.md`](disk/typein/README.md) | Programs to type in rather than load, such as the disc controller test |
| [`roms/README.md`](roms/README.md) | Where the loader finds ROM images, and which ones are not ours to ship |
| [The USB console](#the-usb-console) | Console commands, and the loader's ROM slots, Flash discs and Drum kit tabs |
| [`docs/disc-emulation.md`](docs/disc-emulation.md) | The disc drive and the 54 flash discs: using them first, then how it was built |
| [`docs/two-firmwares.md`](docs/two-firmwares.md) | **Two firmware builds -- the 464's and the 664/6128's -- and why**: which to flash, and how to move the card between machines |
| [`docs/serial-and-midi.md`](docs/serial-and-midi.md) | Serial mode, the MP3 module, and MIDI in and out |
| [`docs/stage5-lambdadrum.md`](docs/stage5-lambdadrum.md) | LambdaDrum: the sample store, the protocol, the pitch measurements |
| [`docs/playcity.md`](docs/playcity.md) | PlayCity's six extra AY channels |
| [`docs/leds.md`](docs/leds.md) | What the ten-segment LED bar shows in each mode |
| [`docs/rom-emulation.md`](docs/rom-emulation.md) | How the card serves expansion ROMs from its eight slots |
| [`docs/ls3-rom-commands.md`](docs/ls3-rom-commands.md) | What TFM's LambdaSpeak III ROM sends, decoded command by command -- the compatibility reference |
| [`docs/futureos.md`](docs/futureos.md) | FutureOS from the card's own slots (fast ROM select, `QS`), the card as its Vortex drive E, the gotchas, and `tools/fosroms.py --card` for older firmware |
| [`docs/allophone-mapping.md`](docs/allophone-mapping.md) | How SP0256-AL2 allophones are spoken in the DECtalk voice |

**How it works**

| | |
|---|---|
| [`docs/board.md`](docs/board.md) | The rev 3 board: pin assignment, parts list, every circuit, cost against LambdaSpeak 3 |
| [`docs/bring-up.md`](docs/bring-up.md) | **Building a card**: solder a stage, test it, then the next -- and how the first rev 3 card did |
| [`docs/pio-primer.md`](docs/pio-primer.md) | PIO explained from this repository's own bus programs |
| [`docs/flash-and-the-bus.md`](docs/flash-and-the-bus.md) | Writing flash while the CPC is fetching instructions from the card |
| [`docs/read-triggered-handshake.md`](docs/read-triggered-handshake.md) | How a CPC read advances the card's reply |
| [`sp0256/README.md`](sp0256/README.md) | The SP0256-AL2 emulation, and the standalone harness |
| [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md) | Where the vendored SP0256 core comes from, and its licence |
| [`docs/upstream-sp0256-sustain.md`](docs/upstream-sp0256-sustain.md) | The SP0256 halt-to-silence report, filed upstream as GmEsoft PR #10 |
| [`emu/traces/README.md`](emu/traces/README.md) | Real floppy controller traces the emulated one is tested against |

**Hardware design files**

| | |
|---|---|
| [`hardware/README.md`](hardware/README.md) | The KiCad schematic and netlist |
| [`hardware/OPENING-THIS.md`](hardware/OPENING-THIS.md) | Opening the project in KiCad |
| [`hardware/conventions.md`](hardware/conventions.md) | Conventions carried over from Perfect Paul II |
| [`kicad/README.md`](kicad/README.md) | The first-draft Core2350B footprint, superseded by `hardware/lib/ls4.pretty/` |
| [`docs/obsolete/`](docs/obsolete/) | **Obsolete:** the rev 1 and rev 2 boards, and the prototype's bring-up log |

**Testing, history and licence**

| | |
|---|---|
| [`docs/evening-tests.md`](docs/evening-tests.md) | Test lists run on the 464, ending with the full regression pass of 2026-11-04, and the 6128 run of 2026-11-06 |
| [`docs/blog/2026-10-03-let-the-challenge-begin.md`](docs/blog/2026-10-03-let-the-challenge-begin.md), [`docs/blog/2026-10-16-halftime-it-speaks.md`](docs/blog/2026-10-16-halftime-it-speaks.md), [`docs/hackaday-final-log.md`](docs/hackaday-final-log.md) | The RetroChallenge blog posts and Hackaday log, as written at the time |
| [`LICENSE-NOTE.md`](LICENSE-NOTE.md) | What is and is not in this repository, and why |

## Status

**Everything below was developed and tested on the rev 2 prototype in a CPC
464,** which passed a full regression pass on 2026-11-04 and 2026-11-05
([`docs/evening-tests.md`](docs/evening-tests.md)), and a 6128 on 2026-11-06
with the 664/6128 build -- below, under the disc drive. **The first rev 3
card passed the same regression pass on 2026-11-27** -- speech software and
games, Amdrum, PlayCity, MIDI out and in, the flash disc library, Parados,
the vector head, CPC Lisp from the card's ROM slots, and the demo disc on
**BASIC 1.0** ([`docs/bring-up.md`](docs/bring-up.md)). Not yet repeated on
rev 3: FutureOS, the Vortex drive, CP/M and the 6128. The firmware is the same
for both boards. The stages are in the order they were built.

**Stage 1: SP0256-AL2 emulation — working**, verified first by rendering all
64 allophones on a PC. [`sp0256/`](sp0256/) holds the emulation and the
protocol code the firmware is built from, and the host tests; its own CMake
target was the stage-1 bring-up build and no longer links.

**Stage 2: CPC interface — working on real hardware.** The `&FBEE`
control-byte dispatcher reproduces LambdaSpeak 3's documented READY/BUSY
indicators, and the PIO bus interface has been running on a CPC 464 since
2026-10-16.

**LambdaSpeak 3 programs run unchanged.** Every control byte LambdaSpeak 3
defines means what it meant there -- `&E8` confirmations off, `&EA` blocking
speech, `&C3` speak the mode -- except `&C7`, which is the short-getter
handshake here and the HAL 9000 quote there; `&C5`, `&C6`, `&EA` and `&EB`
are accepted but not acted on, and `&C8` and `&F2`-`&F4` are unclaimed. The
voices `&B1`-`&B9` are numbered as its
Epson chip numbered them, and Epson mode obeys the chip's `:-)n` voice
switches. What this card adds goes behind `&D0`, which LambdaSpeak 3 never
sends. Until 2026-11-05 six of those bytes meant something else here, and
*The Wrath of the MCPC* spoke its English as SP0256 allophones. The table is in
[`docs/ls3-rom-commands.md`](docs/ls3-rom-commands.md).

**Stage 3: Amdrum — working.** Every write to `&FFxx` is one PCM sample, and
the card applies it from the bus interrupt the instant it arrives, because
the sample *is* the output and there is no buffer to be late into.

**Stage 4: DECtalk — working.** [`firmware/`](firmware/) is the combined
target: the SP0256, the CPC bus, Amdrum and DECtalk in one image. **DECtalk is
not vendored here** -- the core carries proprietary notices from DEC, Fonix
and Force -- so the build points at your own DECtalkMini checkout; see
[Building and flashing](#building-and-flashing).

**One audio path.** DECtalk, the SP0256 and Amdrum are mixed digitally and
leave on a single pin, so the summing op-amp and the ten-way routing DIP switch
are gone. Dropping `pico_audio_pwm` for the mixer also removed the 96 MHz clock
clamp its PIO program forced, so the chip runs at full speed.

**Stage 4b: the DECtalk-backed SSA-1 and DK'tronics modes (`&ED` / `&EC`) --
working.** An allophone stream is buffered and spoken by DECtalk. The
allophone mapping was reworked against the DECtalk core's own phoneme table
and against rendered audio: eleven of the 64 entries were wrong, the pause
codes had lost their durations entirely, and a stray space after every
allophone was breaking coarticulation across whole utterances. The details,
with measurements, are in
[`docs/allophone-mapping.md`](docs/allophone-mapping.md). LambdaSpeak 3 came
up in `&ED`; this card comes up in **`&E2`**, the same SSA-1 interface backed
by the SP0256 emulation -- the chip a real SSA-1 had. SSA-1 software speaks
without being configured first either way.

**Stage 5: LambdaDrum — working.** Polyphonic PCM sample playback, with the
128 KB EEPROM replaced by the top 128 KB of the module's flash, addressed by
the same page numbers so existing software is unaffected. A 16.16 phase
accumulator replaces the AVR's tick counter, which fixes the pitch: the
legacy `speed` byte could only land on 2500000/n, drifting 59 cents out three
octaves up, where note mode holds a tenth of a cent. Three ways to ask for a
pitch — legacy `&FA`-`&FD`, calibrated Hz `&C0`, and note-plus-velocity
`&C1` against a sample table, each of the last two followed by a voice count. Eight voices rather than four, since the limit
was EEPROM bandwidth. [`docs/stage5-lambdadrum.md`](docs/stage5-lambdadrum.md)
has the reverse-engineered protocol and the measurements.

**Stage 6: the rest of the control-byte table — working.** Voice, volume,
speak rate and flush delay (`&8x`-`&Bx`), the getters and their 255-sync
handshake (`&C9`-`&CF`), the DS3231 clock (`&D1`-`&DD`), serial/UART (`&F1`)
and the sample store's upload, download and erase (`&F5`-`&FE`).
`sp0256/host/proto_test` checks them against what LambdaSpeak 3 documents.

Serial mode is also the MP3 player: the Catalex module is a UART device, so
there is no separate MP3 command group.

**Stage 7: expansion-ROM emulation — working, and the card's whole point.**
The card carries **eight** 16 KB slots and answers to any ROM number from 0 to
15. This was going to be a second Pico; it is not, because the main chip
already has A0-A15 and D0-D7 wired for the bus, so it costs two pins rather
than a chip. Answering inside a Z80 memory cycle leaves no room for a CPU, so
the path is PIO to DMA to DMA to PIO and never touches a core. No decode
logic either: the gate array only asserts `/ROMEN` with A14 and A15 agreeing,
so one PIO `jmp pin` on A15 tells an upper-ROM read from a lower-ROM one.
[`docs/rom-emulation.md`](docs/rom-emulation.md) has the details and the
bring-up path. No image is **vendored**: they arrive over USB through the
loader, or from the CPC itself with `|ROMUP`.

**Stage 8: serial mode in full, and MIDI — working.** Serial mode turned out
to be a command language rather than a byte pipe, with an `&FF` escape, a
524-byte cursor-walked buffer, direct and buffered modes and a sixteen-entry
baud table. MIDI needed no subsystem of its own: baud index 6 is 31250 and
the realtime monitor sub-modes are what LambdaSpeak 3 already calls MIDI, so
the work was implementing serial mode properly. What is new is that at MIDI
baud, incoming notes play LambdaDrum samples directly, with the CPC not
involved. [`docs/serial-and-midi.md`](docs/serial-and-midi.md).

**Stage 9: the card's own expansion ROM, and flash that waits its turn.**
73 RSX commands in `rom/lsairom.asm`, all of them in
[`docs/rsx-commands.md`](docs/rsx-commands.md), including two polyphonic
keyboards —
`|PIANO` playing PCM samples out of the card and `|MIDIPIANO` playing a
synthesiser out of the MIDI port — `|MIDINOTE`, `|MIDIPROG`, `|MIDICC` and
`|MIDIPANIC` so a BASIC program can play MIDI without a single `OUT`, a clock
in 1987's own digits, and `|ROMUP`, a CPC reflashing this card's eight ROM
slots from BASIC with no programmer. Getting that last one to work meant
learning the rule the whole day turned on: **while the CPC might need the
card, the card may not stall.** A flash erase parks both cores and disables
interrupts for tens of milliseconds, and the CPC fetches its instructions from
us. Uploads now stage in SRAM and reach flash from the main loop, once the bus
has gone quiet and nothing is speaking.
[`docs/flash-and-the-bus.md`](docs/flash-and-the-bus.md) has the four bugs
that taught it and what it means for disc emulation. The demo disc is
`disk/lambdaspeak-ai.dsk` and `.hfe`, both committed so it runs without a
toolchain; [`disk/README.md`](disk/README.md) lists what is on it.

**Letter-to-sound for the SP0256 — working.** English text spoken in the
SP0256 voice with **neither the DK'tronics nor the SSA-1 ROM fitted**, which
was the reason to want it: before this, their `|SAY` was the only way.
`sp0256/src/nrl.c` implements the NRL rules (US Naval Research Laboratory,
Elovitz et al., 1976), written fresh rather than extracted from Amstrad's 1985
driver, because this repository carries no third-party binaries beyond the
GPL SP0256 core in `sp0256/vendor/`, which includes the SP0256-AL2 mask ROM
image -- see [`LICENSE-NOTE.md`](LICENSE-NOTE.md). It lives in the firmware, so it works
from BASIC with no ROM at all: `&D0 &40 0`, the text and a carriage return
speak it, and `&D0 &41 0` hands the allophones back instead. The ROM wraps the
two as `|SPO` and `|PHON`. (They were `&E8` and `&E9` until 2026-11-05, when
the card gave LambdaSpeak 3 its own bytes back --
[`docs/ls3-rom-commands.md`](docs/ls3-rom-commands.md).) `sp0256/host/say_rules` runs the rules on a PC.

**Six more AY channels — PlayCity, playing on the 464.**
On video: [the feature test](https://youtu.be/MEFUrOFwrFc), and
[ReSeT #10 — the author's own music disc — on a 464 with Revaldhino's RAM
expansion](https://youtu.be/uOQfZ--aUxk).
[`sp0256/src/psg.c`](sp0256/src/psg.c) is the sound chip and
[`playcity.c`](sp0256/src/playcity.c) the board: two PSGs, the CTC channel
that sets their clock, and the port decode. **Every PlayCity port is a
write**, so the bus interface's write watcher already catches them and no PIO
state machine is needed at all — no hardware change, no board space, no port
conflict.

What proves it is not our own test pattern but the card author's own
software: `ARKOSPC.DSK`, a machine-code Arkos player, plays correctly through
the emulation with 45,504 matched writes and no starved reads. Replaying its
register stream through `playcity.c` on the host agrees with MAME's own
PlayCity device to **0 cents** of pitch offset over 27 seconds of six-channel
music.

Getting there cost three faults worth knowing about — the watcher's ISR
dropped every `&F8xx` write before the drain saw it; `|PCCLOCK` alone made
the mixer render six *silent* channels; and the per-sample path had to be
pinned in SRAM, because moving it in flash alone swung the main loop by 5 µs
against a 10.25 µs budget. [`docs/playcity.md`](docs/playcity.md) has all
three, with the measurements.

The boot greeting doubles its sung "LambdaSpeak A I ready" on the chips,
in chords over a bass; console `C` plays it on demand. Then the SP0256-AL2
says it alone, DECtalk reads the time, and the gong ends it -- one voice at a
time.

**Disc emulation — working, on a CPC 464 with no disc interface fitted.**
The card is a uPD765 floppy controller and a drive: AMSDOS or Parados runs
from one of its ROM slots as ROM 7, and `CAT`, `LOAD`, `RUN`, `SAVE` and
CP/M's `FORMAT` all work against a disc image in its PSRAM. It keeps **54
discs in its own flash** and swaps them in and out of the drive
(`|LOADFLASHDISC,n`, `|SAVEFLASHDISC,n`, `|FLASHDISC`, `|FLASHDISCS`,
`|ERASEFLASHDISC,n`, or the loader's *Flash discs* tab); a power cut reloads
the disc the drive held. D4 and D5 are the drive's READ and WRITE lights, and
the bytes go past on the LED bar.
[`docs/disc-emulation.md`](docs/disc-emulation.md) has how to use it and how it
was got working. The CPC 664 and 6128 have a controller built in, so they run a
firmware build without it (`-DCPC_664_6128=ON`, see *Building and flashing*):
it never answers the controller's ports or ROM 7, and the flash disc library
is off. **A 6128 ran it on 2026-11-06** ([on video](https://youtu.be/BUJfYy5Dpf0)) and passed everything tried: Star Wars
from the machine's own drive (a Gotek) with the card on the bus, `SAVE` and
`LOAD` on a real disc, CP/M Plus from system disc 1 -- the 128K bank switching
-- the vector head, Roland in Space in SSA-1 and DK'tronics mode, the Arkos
PlayCity player, `|BIGCLOCK`, MIDI (`|MIDIPIANO`, TRACKER), LambdaDrum, `SEQ`
and Amdrum; `|FLASHDISCS` says there are no flash discs in this firmware. The
664 is untried.

**What the image uses**, as built on 2026-11-05:

| | |
|---|---|
| Flash | 898 KB of the module's 16 MB, 388 KB of it DECtalk's dictionary |
| RAM | 417 KB of 520 KB, 128 KB of it the eight ROM slot mirrors |
| PSRAM | 2 MB and 24 bytes of the module's 8 MB: the drive's disc (1 MB), the disc's bookkeeping, and a staging area for disc uploads into flash (1 MB). On a 2 MB module only the staging area's last 24 bytes would fall off the end, and only a disc image within 24 bytes of 1 MB reaches them |
| Flash for discs | 54 slots of 256 KB from 2.24 MB, below the ROM slots and the drum store |
| Flash for samples | the top 128 KB, LambdaDrum's sample store |

**The board is rev 3, and it is ready to build.** Its gerbers, bill of
materials and schematic are in [`hardware/`](hardware/), exactly as the
tested cards were made. [`docs/board.md`](docs/board.md) describes it circuit
by circuit, and [`docs/bring-up.md`](docs/bring-up.md) builds one in stages,
testing each before the next. The first rev 3 card was built on 2026-11-27
and passed every stage and the full regression pass.

Rev 1 (ordered, never built) and rev 2 (the prototype the firmware was
developed on) are obsolete. What they were and why rev 3 replaced them is in
[`docs/obsolete/`](docs/obsolete/), and each revision's artwork is at its git
tag: `rev1-fabricated`, `rev2`, `rev3`.

## What it replaces

Costed from both bills of materials, at what each takes to build today:

| | LambdaSpeak 3 | LambdaSpeak 4 |
|---|---:|---:|
| board parts | $80.78 | ≈ $28 |
| off-board modules | $42.00 | $7.00 |
| PCB | $10.00 | $10.00 |
| **total** | **≈ $133** | **≈ $45** |

Five parts account for nearly all of it — the **SP0256-AL2** at ~$50, the
**Epson S1V30120** TTS board at ~$35, an ATmega644P, an XC9572 CPLD with its
PLCC-84 socket, and a 25LC1024 EEPROM. **About $103 of silicon, replaced by
one $14 module.** A single vintage SP0256 now costs more than an entire
LambdaSpeak 4, which is the best argument there is for emulating it.

The detail, and what to trust in it, is in
[`docs/board.md`](docs/board.md#against-lambdaspeak-3).

## Wanted next

**Running the 664/6128 build on a 664.** It passed everything tried on a
6128 on 2026-11-06 (*Status*, under the disc drive). The 664 has the same
built-in controller and AMSDOS at ROM 7, so it is expected to work, but it has
not been tried.

**The second Core2350B chip set.** Modules sold as the 8 MB Core2350B have
shipped with two different flash and PSRAM chips. Both cards so far had Puya
flash and `EMI7016` PSRAM; the later XMC flash and AP Memory PSRAM should be a
drop-in, but no card with them has been through
[`docs/bring-up.md`](docs/bring-up.md) yet ([`docs/board.md`](docs/board.md),
*Choosing the module*).

**Rev 3 in a 6128.** The firmware is the same for both revisions and the rev 2
prototype passed on a 6128, but rev 3 has only been in a 464 so far.

**`|BIGCLOCK` while the card speaks.** The hour sometimes reads 00 for a
moment, with the minutes and seconds right: a clock read racing the speech.
Harmless, and parked.

## Building and flashing

The firmware needs the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
2.3.0 or later (for `hardware_psram`), found through `PICO_SDK_PATH`, an Arm
GCC toolchain (`arm-none-eabi-gcc`), and a checkout of
[DECtalkMini](https://github.com/dectalk/DECtalkMini) -- the directory holding
its `src/` and `include/`. It vendors none of DECtalk, because the core is not
ours to redistribute — see [`LICENSE-NOTE.md`](LICENSE-NOTE.md). The tools
below assume Linux: `/dev/ttyACM*`, an automounter, `stty`.

```
cmake -S firmware -B firmware/build -DDECTALKMINI_PATH=/path/to/DECtalkMini
cmake --build firmware/build -j8          # -> firmware/build/lambdaspeak4.uf2
```

**For a CPC 664 or 6128**, build it again with `-DCPC_664_6128=ON`, in a
directory of its own:

```
cmake -S firmware -B firmware/build-6128 -DDECTALKMINI_PATH=/path/to/DECtalkMini \
      -DCPC_664_6128=ON
cmake --build firmware/build-6128 -j8     # -> firmware/build-6128/lambdaspeak4.uf2
./tools/flash.sh firmware/build-6128/lambdaspeak4.uf2
```

Those machines have their own uPD765 on `&FB7E`/`&FB7F`, so this build never
answers those reads -- the card and the machine would drive the data bus on
the same cycle -- and leaves the flash disc library off, its slots untouched
for when the card goes back into a 464. Its drive is a **Vortex F1-S/D at
`&FBF6`/`&FBF7`** instead, for VDOS 2.11 beside the machine's own drive (a
disc goes in from the PC with `tools/dskloader.py`; on a 6128 on 2026-11-17 it was FutureOS's drive E).
[`docs/two-firmwares.md`](docs/two-firmwares.md) explains why there are two builds and how to move
the card between machines -- flash first, then move it. Its console banner says which build
it is. **It never answers ROM 7**, whatever a slot is set to: the 664/6128's
own AMSDOS answers 7 regardless of `ROMDIS`. Tried on a 6128 with Parados in a
slot at 7 (2026-11-06): the card served Parados's code, no Parados banner
appeared, and the machine came up on its own AMSDOS -- both were driving the
data bus. A slot can still be set to 7 for when the card goes back into a 464.

Flashing needs no button, no `sudo` and no `picotool`:

```
./tools/flash.sh                          # or: ./tools/flash.sh other.uf2
```

It opens the USB serial port at 1200 baud, which the Pico SDK treats as
"reboot into BOOTSEL", waits for the mass-storage device and copies the UF2 in.
That works whatever is already flashed, which is why it beats the firmware's
own `BL` command. **`flash.sh` needs no `picotool`**, so no udev rules and no
`sudo`: the mass-storage copy needs no privileges at all.

It retries the copy, because the automounter sometimes has the volume up
before it is writable and a single `cp` then fails with a confusing
"permission denied". `PORT=`, `MOUNT=` and the UF2 path can all be overridden.

**Never reflash while a diagnostic trace is being collected**: the reset
clears it, because the trace lives in RAM.

### The other things that run without hardware

```sh
make -C sp0256/host            # builds every test below

sp0256/host/proto_test         # the control-byte protocol, end to end
sp0256/host/psg_test           # the PlayCity sound chip, by rendering and
                               #   measuring against the CPC's note table
sp0256/host/playcity_test      # its port decode, driven as Arkos drives it
sp0256/host/dsk_test --sweep ~/Downloads   # .dsk/.edsk reading, on real images
sp0256/host/upd765_test emu/traces/fixture.dsk emu/traces/amsdos-cat-run.txt
                               # the disc controller, replaying captures of a
                               #   real one, comparing every byte and the MSR
sp0256/host/geometry_test      # every sector of 40- and 80-track, one- and
                               #   two-sided discs, through the controller
sp0256/host/sector_test        # what copy protection asks: dumped CRC errors,
                               #   weak sectors, ids with no data, FORMAT
sp0256/host/fdcsim emu/traces/fixture.dsk   # the card's disc path, driven by
                               #   a model of Parados's own access routines.
                               #   Built with -DLS4_CPC_664_6128=1 it must FAIL:
                               #   the card answers no status read at all
sp0256/host/fdcsim emu/traces/fixture.dsk -t emu/traces/parados-save.txt
                               # a real controller's capture, replayed through
                               #   the card's fdc.c; any of the four traces
tools/hfe2dsk.py disk/lambdaspeak-ai.hfe --check disk/lambdaspeak-ai.dsk
                               # the Gotek image holds the same sectors as the
                               #   .dsk (and hfe2dsk.py turns any .hfe into one)

./tools/run_rom.sh             # the expansion ROM in MAME, against a stub card
./tools/run_midipiano.sh       # |MIDIPIANO, decoding the MIDI it puts on the bus
./tools/run_midiplay.sh        # the song player, in MAME

cd disk && python3 ../tools/mkcpcdisk.py lambdaspeak-ai \
    src/*.BAS asm/ALF.BIN asm/AMDRUM.BIN asm/MPLAY.BIN \
    pcm/GHOST1.WAV pcm/GHOST2.WAV pcm/PIANO.WAV rom/TEST.ROM   # the demo disc
```

**A surprising amount of this card can be tested with no card.** The protocol,
the sound chip, the disc controller and the image reader all run on the host;
MAME covers the bus side, including things the hardware cannot easily show —
`emu/fdctrace.lua` captured what a real uPD765 answers, and that capture is
now the disc controller's regression test.

`proto_test` is the one to run after touching anything in `sp0256/src`. It
covers the modes, the getters, the sample store, the ROM slots, the LED bar,
MIDI both ways and the serial command set. `tools/run_midiplay.sh` boots the
demo disc in MAME and checks every MIDI byte the CPC writes against the song
data; it needs `mame`, `xvfb-run` and a CPC ROM set in `$CPCROMS`.
`run_rom.sh` and `run_midipiano.sh` need the same, and also a checkout of the
[vector head](https://github.com/lambdamikel/animated-speaking-cpc-vector-head)
beside this one (or `VH=` pointing at it), whose `src/tools.sh` they use.

## The USB console

The card carries a console on its USB serial port. It is the main way to see
what the hardware is actually doing, and it costs the bus nothing — the read
is non-blocking, polled from the same loop that services the CPC.

### Connecting

The card appears as a USB CDC device, normally `/dev/ttyACM0`. The baud rate
is ignored (it is USB, not a real UART), **except for 1200, which reboots the
card into BOOTSEL** — that is how it gets reflashed, so do not pick 1200 by
accident.

```
picocom /dev/ttyACM0            # exit with ctrl-A ctrl-X
minicom -D /dev/ttyACM0
screen /dev/ttyACM0             # exit with ctrl-A k
```

To watch without typing, `cat /dev/ttyACM0` is enough. The card prints its
help on boot.

**Commands are single keys and need no Enter.** A few are spelled out —
`BL`, `KIT`, `ROM`, `GO`, `VX`, `QS`, `DSK` and the `L` family (`LL`, `LG`, `LW`, `LX`,
`LS`, `LR`) — and those want their letters within a second of each other. They are spelled out on purpose: a stray `R` on this port would
otherwise start a 16 KB transfer and sit waiting for data nobody is sending,
on a loop that is also servicing the CPC bus.

### Commands

| key | what it does |
|---|---|
| `d` | bus dump: the status byte, every read state machine's PC and FIFO levels, counters, and the `/IORQ`-`/RD`-`/WR` pull probe |
| `h` | replay Roland in Space's three-read detection handshake, in all four speech modes, without the CPC -- and once more as a game meets it after a disc load, checking that the disc controller hands `&FBFE` back at once |
| `c` | re-arm the speech-port trace (`d` dumps it) |
| `a` | audio probe: the mixer's sources and peak levels |
| `f` | profile the main loop: its worst pass, and where the time went |
| `l` | print every DECtalk line the card builds (on/off) |
| `w` | speak a numbered test line ("This is line 1.") through DECtalk, without the CPC |
| `C` | the PlayCity ready sequence — the greeting's sung melody doubled on the chips, with chords and bass. It drives `playcity_bus_write()` directly, so it tests the decode, both chips and the mixer without the CPC |
| `o` | cycle the SP0256 release tail: sustain-until-next-allophone (what the real chip does), silence, 150 ms (the boot default), 300 ms, 900 ms |
| `v` | cycle the `&ED`/`&EC` allophone timing: `FULL` (native lengths, the default), then `NONE` (DECtalk chooses), then `PAUSES` |
| `k` | build the five-voice kit into the sample store |
| `t` | play a drum pattern |
| `y` | play a scale in note mode |
| `u` | drum timing check |
| `0`–`9` | trigger that sample |
| `KIT` | receive a kit over USB — `tools/kitloader.py` and the loader's *Drum kit* tab drive this |
| `s` | serial/UART report |
| `S` | MP3: reset, set volume, play `01/001.mp3` |
| `X` | MP3 stop — `S` resets and plays, so it cannot stop anything |
| `P` / `p` | MP3 pause / resume |
| `<` / `>` | MP3 previous / next track |
| `n` | expansion-ROM slots: numbers, headers, name tables, which is active, and the main loop's microseconds per pass |
| `T` | read the DS3231 — the same path the `&DD`–`&D1` commands use |
| `ROM` | upload a 16 KB ROM image — `tools/romloader.py` drives this |
| `N` | `N<slot><number>`: give a ROM slot a number (255 silences it) without re-uploading it |
| `F` | the disc controller: whether it answers reads, counters, the last command and result, the status it published |
| `GO` | the card is the disc drive (on/off). Remembered in flash, on by default; the 664/6128 build answers only at the Vortex pair -- see *Building and flashing*. It lends &FAEE/&FBFE to the controller only while the CPC is using the drive |
| `VX` | the drive's port pair: `&FB7E` (DDI-1: AMSDOS, Parados, VDOS 2.0) or `&FBF6` (Vortex F1-S/D, for VDOS). Remembered in flash. From the CPC, `\|DDI1` and `\|VORTEX` switch it together with the DOS ROM -- `docs/disc-emulation.md`, *The Vortex drive* |
| `QS` | the fast ROM select (on/off): ROM selects applied by PIO and DMA about 0.15 µs after the CPC's `OUT`, instead of by the bus interrupt. Remembered in flash; off on fresh flash. FutureOS needs it -- `docs/futureos.md` |
| `DSK` | `DSK<4-byte length><bytes>`: a `.dsk` straight into the drive (PSRAM) — `tools/dskloader.py` drives this |
| `LL` | the flash disc library: which disc is in the drive, the job running, what the card is waiting on before it may erase, and every used slot |
| `LG`/`LW`/`LX` | `LG<n>` puts flash disc n in the drive, `LW<n>` saves the drive into slot n (`0`: back where it came from), `LX<n>` erases slot n |
| `LS` | `LS<slot><length><label length><label><bytes>`: a `.dsk` straight into a flash slot — `tools/dskloader.py --slot` and the loader's disc tab drive this |
| `LR` | `LR<slot>`: a disc back to the PC as hex lines, `LR` 0 the drive's working copy — `tools/dskloader.py --get` and the disc tab's *save to the PC…* drive this |
| `Y` / `Z` | dump / re-arm the execution trace: the last 8192 addresses the CPC fetched from our ROMs, with ROM selects, ROM enables, controller writes and interrupt acknowledges interleaved. How the disc bug was found |
| `z` | the execution trace free-running: no trigger, nothing freezes it, so `Y` shows the last 8192 fetches before a hang and the interrupt acknowledges -- the PC -- after it. Dump it before any reset |
| `x` | the hang recorder: an NMI every 100 ms restarts the card when interrupts are stuck for 2 s, or the main loop for 3 s while the CPC is on; `x` prints what it caught (PC, exception, IRQs, stack) and the last samples before the restart. `x!` / `x@` hang the card on purpose to test it -- `docs/futureos.md` |
| `M` | the PSRAM found at boot: its size, the chip's read-ID, and the disc in the drive. Only a report, so any time is fine |
| `BL` | reboot into BOOTSEL — `tools/flash.sh` prefers the 1200-baud touch, which works whatever is already flashed |

**Flash writes wait their turn.** An erase parks core 1, which is DECtalk,
and turns interrupts off for tens of milliseconds -- while the CPC may be
fetching its instructions from the card. So nothing is written to flash on
arrival: a ROM from `ROM` or `|ROMUP`, a kit from `KIT`, samples from
`&FE`/`&F9`, all land in SRAM first, and the main loop commits them a sector
at a time, 40 ms apart, only once the bus has been quiet for 250 ms, nothing
is speaking and the boot greeting has finished. The console says
`rom: slot written` or `drum: store written` when it is done. A ROM is live
the moment it is in SRAM; the commit is what makes it survive a power cut.

`tools/romloader.py` also waits for the card to be quiet before it starts --
it polls `'a'` until it reports `dectalk ring: 0 queued` and a zero peak --
so an upload never competes with the greeting.

### The loader: ROMs, flash discs and drum kits

`tools/romloader.py` is a Tkinter window over the USB console, for the jobs
that are tedious by hand: what each of the eight ROM slots holds and answers
to, the 54 flash discs and the drive, and the drum kit in the sample store.

```
tools/romloader.sh [port]        # checks tkinter and pyserial first, then starts it
python3 tools/romloader.py [port]
```

Three tabs, one card: **ROM slots**, below, then **Flash discs** and **Drum
kit**. The port box and *Rescan* at the top serve all three -- *Rescan*
looks for ports and reads the card again -- and everything
goes through one worker thread, so a ROM upload, a disc store and a kit can
never interleave on the wire. `romloader.sh` checks for tkinter and pyserial first and says which
port it will open, because those are the three reasons it does not start.

Eight slots, one pulldown each. Changing a pulldown changes the slot, there and
then — there is no image to pick first, no slot to pick afterwards, and no
upload button:

```
Slot 0   [head  v]  ROM [3 v]   vector head, |VH — answers to ROM 3
Slot 1   [empty v]  ROM [1 v]   empty — silent, would be stored as ROM 1
Slot 2   [      v]  ROM [5 v]   an image this tool does not recognise
Slot 3   [empty v]  ROM [6 v]   empty — silent, would be stored as ROM 6
```

The image choices are `empty`, one per image the loader knows — `lsai`,
`head`, `ls3`, `dk`, and the disc ROMs if you have them — and `file…`, which
asks for any 16 KB CPC ROM on disk. An image that is not there is left out
rather than offered and broken, so dropping a ROM into `roms/` makes its
choice appear with no code change. `roms/README.md` has the paths.

**The favourites download themselves.** `head`, `ls3`, `dk`, the speech
discs and games and the Schneider welcome disc on the *Flash discs* tab, and the DR-660 kits on the *Drum
kit* tab live in two other public repositories, LambdaSpeak3 and the vector
head, not in this one. A checkout of those beside this one is used first.
Without one, the entry is still offered, marked *downloads on first use*,
and picking it fetches the file from GitHub at a fixed commit, checks it
against the SHA-256 in `tools/fetch.json`, and keeps it in
`~/.cache/lambdaspeak4`. `python3 tools/fetch.py` lists what is local, cached
or still remote; `--get` fetches everything at once, before going offline;
`--update` rebuilds the manifest after those repositories change. AMSDOS,
Parados and the CP/M discs are not ours or Mike's to publish, so they are
found only where you keep them: AMSDOS and Parados as `roms/AMSDOS.ROM` and
`roms/PARADOS.ROM`, the CP/M discs only if present at the paths in
`DISC_BUILTINS` in `tools/romloader.py` -- or pick any of them with `file…`.

Each pulldown comes up showing what is actually in its slot. A programmatic
set does not fire the load, so reading the card back never uploads anything by
itself.

**One disc ROM, at 7.** AMSDOS is ROM 7 in every CPC with a drive, and Parados
replaces it there; two at once would both patch the cassette jumpblock and
both claim memory. So the top of the tab has **Disc ROM, answering to 7:
none / amsdos / parados**. Choosing one renumbers the slot that already holds
it, or stores it -- into an empty slot, else the slot answering to 7, else a
silent one, asking before it replaces anything -- and silences any other disc
ROM, keeping its image. So with a slot free, AMSDOS and Parados both stay on
the card and switching between them is only a renumbering. `none` silences them all. A disc ROM picked in a slot's
own pulldown also goes in as 7, and 7 is not offered to anything else.
AMSDOS and Parados are read from `roms/AMSDOS.ROM` and `roms/PARADOS.ROM`,
else from zips if present at the paths in `BUILTINS` in `tools/romloader.py`;
`roms/README.md` has the paths. Note that CP/M 2.2's BIOS lives in the
disc ROM -- `|CPM` needs AMSDOS (or Parados) at 7.

Renumbering a slot uses the console's `N<slot><number>`, which needs no image,
so every slot's ROM box works -- including one holding a ROM nobody
recognises.

#### Flash discs

The second tab does for the 54 flash disc slots what the first does for ROMs:
one pulldown per slot, and changing it changes the slot, there and then.

```
The drive
  In the drive: flash disc 8 — my games
  Put in the drive: [8: my games          v]  [Save it back to its slot]  [A .dsk into the drive only…]

Flash discs — 54 slots of 256 KB
  Disc 1    [lambdaspeak-ai.dsk   v]  191 KB
  Disc 2    [demo disc (fixture)  v]  191 KB — changed since it was a file here, or never was one
  Disc 3    [empty                v]  free
  Disc 8    [my games             v]  191 KB
  Disc 10 ◀ [Batman Forever (One… v]  839 KB, 4 slots   ← in the drive
  Disc 11   [                     v]  part of disc 10
  Disc 12   [                     v]  part of disc 10
  Disc 13   [                     v]  part of disc 10
  Disc 14   [empty                v]  free
```

A slot's pulldown offers `empty` (erase it), `the drive's disc` (save what the
CPC has been writing to), the speech discs by name -- the SSA-1 and
DK'tronics software, Roland in Space (one image, which drives either
synthesiser) and the other speech games, from the LambdaSpeak 3 repo -- and
the CP/M 2.2 and CP/M Plus system discs if present at the paths in
`DISC_BUILTINS`, then every `.dsk` found in `disk/`, `emu/traces/` and
`~/Downloads`, `file…` for any other -- there are a lot of images, so they
are a pulldown rather than buttons -- and `save to the PC…`, which copies the
disc in that slot back into a file. The drive line has the same for the
drive's working copy, the only place a disc the CPC saved to exists until it
goes back to a slot. Anything that would destroy a disc asks
first, because a flash disc can hold the only copy of what the CPC saved.

A slot is named by **measurement**: its header holds the image's length and
byte sum, and a slot that matches a file on disk is shown as that file. One
that matches nothing shows the label it was stored with. Files picked with
`file…` are remembered, by path only, in `disk/known.json` (ignored by git).

The drive line puts another disc in -- writing the old one back first if the
CPC changed it, as `|LOADFLASHDISC` does -- and saves the drive back to its
slot. *A .dsk into the drive only* skips flash altogether: the image goes
straight into the drive's PSRAM, to try a disc without giving it a slot.

**Where the images come from.** `disk/`, `emu/traces/` and `~/Downloads`,
three folders deep, plus anything picked with `file…` before. Files over
1 MB, and files that do not start `MV - CPC` or `EXTENDED`, are left out:
the drive could not mount them. Two files with one name get their folder
added, so the pulldown never shows two identical entries.

**Big discs take several slots.** A slot is 256 KB including a 4 KB header,
so an 80-track or double-sided image runs on into the slots after it -- an
80x2 disc takes three or four. Those rows read `part of disc 10` and are
locked; choosing `empty` on the first one frees them all. A disc is only
stored where it fits: picking a big image for a slot whose next slots hold
another disc is refused with `no room there`, and nothing is erased.

**Progress and the log.** The bar's first half is the bytes going over USB,
the second half the card writing (or comparing) flash sectors. The log
underneath says what each step did. A job that stops moving says why after a
few seconds, with the card's own gate line, for example
`waiting — gate: speech idle, greeting done, ROM fetch 3 ms ago, motor ON, …`.
The card erases flash only once the CPC has gone 20 ms without running code
from one of its ROMs, with the drive motor off -- or on for more than ten
seconds, a cap for software that leaves it on for good -- and nothing
speaking. The CPC can stay on throughout; a store started while it is busy
just runs a little later.

**Done, refused, or stopped.** A store ends with `flash disc N: done ✓  …
checksum matches` -- the tool reads the slot back and compares, rather than
taking the card's word. Nothing is sent until the card has said it is taking
the disc (`-> stage`), so a card that refuses, or does not answer at all,
gets a message in a second or two instead of 200 KB it would read as
commands. A card that stops answering during a job is given up on after
5 s. **Cancel**, beside the bar, stops the upload -- nothing is stored, the
card drops a stream that stops -- or stops waiting for a job, which the card
then finishes on its own; *Rescan* shows when it has.

**It reads the card when it opens, after each of its own jobs, and whenever
the tab is opened.** A disc changed from the CPC with `|LOADFLASHDISC` while
the tab is showing appears after *Rescan* at the top, which reads the ROM
slots and the discs again as well as the ports. It does not poll.

The same from the command line, which the tab uses underneath:

```
tools/dskloader.py game.dsk --slot 3      tools/dskloader.py --list
tools/dskloader.py --load 3               tools/dskloader.py --save 0
tools/dskloader.py --erase 3              tools/dskloader.py game.dsk   (the drive only)
tools/dskloader.py --get 3 my.dsk         tools/dskloader.py --get 0 drive.dsk
```

#### Drum kit

The third tab puts a folder of samples into the card's sample store as a
LambdaDrum kit, which is what `tools/kitloader.py` does from a shell. The Boss
DR-660 kit from the LambdaSpeak 3 repo is offered by name, at 16 kHz and at
11 kHz, and `folder…` takes any other: headerless unsigned 8-bit PCM with 127
as silence, which the DR-660 files are despite their `.wav`, or real WAVs.

```
Folder:  [Boss DR-660, 16 kHz — what SEQ and DRUMMER expect  v]
Rate (Hz) [16000 v]     Root note [60]   [x] trim trailing silence

  voice   start page   pages     ms
  bd               1       8    256
  snare            9      12    384
  ...
  cymbal         160      34   1088
193 of 255 pages, 62 spare — reaches PIANO.BAS's piano and GHOST.BAS's sample
[Upload to the card]  [=========            ]
```

The table is the kit exactly as it will land, before anything is sent,
because `SEQ.BAS` and `DRUMMER.BAS` play it by page number and only work with
the 16 kHz DR-660 layout. An upload replaces the store from page 1 up and the
whole sample table. **The CPC must be off**: the card reads a kit in a loop of
its own and stops serving the bus meanwhile. The tab checks before it sends --
from the bus control lines, not from the activity counters, which stand still
just the same with the CPC idling at Ready -- and refuses while it is on.

The same from the command line:

```
tools/kitloader.py "../LambdaSpeak3/cpc/samples/lambdadrum boss dr660/16khz for cpc"
tools/kitloader.py --rate 11025 ".../11khz for cpc"
tools/kitloader.py --dry-run DIR      # the table only, nothing sent
```

It makes the same check and refuses with the CPC on; `--cpc-on` overrides it.

#### Recognising what is in a slot

The card reports a header and a name-table address — six bytes — and never a
filename. Everything the loader says about a slot's contents comes from
matching those six bytes, strongest knowledge first:

1. **a built-in**, matched by fingerprint — named outright
2. **something this session stored**, re-checked against the file on disk
3. **something an earlier run stored**, from `roms/known.json`, which the
   loader appends to whenever it sends a file — marked `(from an earlier run)`
4. **several known files sharing one fingerprint** — it says
   `A.ROM or B.ROM — same header, so which one is unknown` and names neither

Six bytes is not a strong identity: type 1, version 1.0, name table at `&C009`
is a very ordinary thing for a CPC ROM to be. That is why case 4 exists and
why the database stores a *list* per fingerprint.

`roms/known.json` holds local paths, so it is gitignored; a file that has
moved or changed since is ignored rather than believed.

`empty` silences the slot — an empty image, armed to nothing. That is the
gentle way out of a ROM that hangs the CPC at boot, and it is why the firmware
has an "answer to nothing" number at all.

#### ROM numbers

**Each of the eight slots must answer to a different number**, or two ROMs
reply to one select and the bus cannot arbitrate it. That is enforced by
construction rather than checked: a slot's ROM pulldown only offers numbers no
other slot holds, so a clash cannot be expressed. Reserving one takes it out of
the other seven lists at once.

Eight is as many as is worth having. The CPC's firmware walks ROM numbers 0 to
15 and no further, of which 0 is BASIC and 7 is AMSDOS on a disc machine, so
fourteen numbers exist for every expansion ROM in the machine put together.

Three numbers are never *proposed*: 0 is BASIC, 4 is FutureOS, 7 is AMSDOS on
a 464 with a DDI-1. The row says so when one is in use — `(FutureOS wants 4)`.
All three can still be chosen deliberately, because a machine with no
FutureOS has 4 going spare and that is not this tool's business to forbid.

A slot keeps the number it already answers to, so re-loading an image never
moves it. A silent slot takes the first free number that nothing else wants —
1, 2, 3, 5, 6, 8, 9, 10 as slots come free — and setting its number before choosing an
image is how you decide where that image lands.

Changing the number of a slot that already holds an image sends the
console's `N<slot><number>`, which needs no image, so it works for any slot,
recognised or not.

Reset the CPC after any slot change: it reads the ROM list only at boot.

**Changing which ROM numbers the slots answer to crashes a running CPC, and
that is not a fault.** The CPC walks the ROM list once at boot, initialises
each background ROM it finds and keeps pointers into them. Assigning or
clearing a number with `&D0` takes effect immediately, so the next ROM call —
and BASIC makes them constantly — jumps into a ROM that has either appeared or
vanished since the machine last looked. **Reset the CPC after any `&D0`.** It
is the same as pulling a ROM card out of a live machine, and the slot-to-number
map lives in flash precisely so it survives that reset.

Worth checking before blaming anything else, too: a slot left assigned from an
earlier session is a card claiming a ROM number that unrelated software may
expect to be empty. `n` lists them.

### Three worth knowing

**`s` before blaming anything serial.** It prints the GPIO function select for
GP30/GP31, and that single number is the whole proof: **11** is `UART_AUX` and
works, **2** is `CTS`/`RTS` and silently sends nothing. It needs no module, no
cable and no CPC. MIDI, the MP3 module and the FTDI path all hang off it.

**`h` before blaming a game.** The handshake Roland polls is three reads
inside 25 µs, which is too tight to judge from BASIC and too tight for the
main loop to serve. `h` walks that timeline in firmware and prints what the
CPC would have been handed, so a change to the read path can be checked
without loading anything. Each timeline runs twice and only the second
counts, because the test itself calls code in flash and its first pass after
a reflash read "+4 µs" at +11; and during the boot greeting it refuses ("h again in a
moment") rather than fail, since the Emu modes take their busy bit from DECtalk and really are busy while it
plays.

**`d` reports what the CPC received, not what the firmware intended.** That
distinction is the one that broke a two-day deadlock: the trace first logged
what the firmware believed it had served, which agreed with the firmware at
every step while the CPC was getting something else. One PIO instruction
making the state machine report its own served byte is what settled it.

## Reading the PIO

[`docs/pio-primer.md`](docs/pio-primer.md) explains what PIO is and how the
programs here work, taught from `cpc_bus.pio` and `rom_emu.pio` rather than
from toy examples -- including why the CPLD disappears, why the address and
data buses must be consecutive, and the shift trick that lets PIO build a
memory pointer with no arithmetic.

## Licence

GPL-3, matching LambdaSpeak 3 — see [`LICENSE`](LICENSE).

**The DECtalk core is not in this repository**, and neither is TFM's RSX
ROM. [`LICENSE-NOTE.md`](LICENSE-NOTE.md) says what is here, what is not,
and why; [`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md)
has the provenance of the vendored SP0256 core.
