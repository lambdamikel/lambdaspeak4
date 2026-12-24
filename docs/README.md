# For developers

How LambdaSpeak 4 works and how it was built: the documentation index, what
was built in which order, and what the firmware uses. To build and use a card,
the top-level [`README.md`](../README.md) is the place to start.

## Documentation

**Using the card**

| | |
|---|---|
| [`docs/rsx-commands.md`](rsx-commands.md) | **Every RSX the LSAI ROM adds** -- parameters, what each does, the mode it needs, the bytes it sends -- with the BASIC 1.0 rules and worked examples |
| [`rom/README.md`](../rom/README.md) | The LSAI ROM itself: building it, getting it onto the card, how its getters read replies |
| [`disk/README.md`](../disk/README.md) | The demo disc: every program on it, and which ones need the ROM; the Vortex demo disc; and `DSKCOPY`, which writes the card's disc onto a real one |
| [`disk/typein/README.md`](../disk/typein/README.md) | Programs to type in rather than load, such as the disc controller test |
| [`roms/README.md`](../roms/README.md) | Where the loader finds ROM images, and which ones are not ours to ship |
| [`docs/firmware.md`](firmware.md) | Building the firmware and flashing it |
| [`docs/known-issues.md`](known-issues.md) | Known issues, and the setups still to test |
| [The USB console](console.md) | Console commands, and the loader's ROM slots, Flash discs and Drum kit tabs |
| [`docs/disc-emulation.md`](disc-emulation.md) | The disc drive and the 54 flash discs: using them first, then how it was built |
| [`docs/two-firmwares.md`](two-firmwares.md) | **Two firmware builds -- the 464's and the 664/6128's -- and why**: which to flash, and how to move the card between machines |
| [`docs/serial-and-midi.md`](serial-and-midi.md) | Serial mode, the MP3 module, and MIDI in and out |
| [`docs/stage5-lambdadrum.md`](stage5-lambdadrum.md) | LambdaDrum: the sample store, the protocol, the pitch measurements |
| [`docs/playcity.md`](playcity.md) | PlayCity's six extra AY channels |
| [`docs/adlib.md`](adlib.md) | The AdLib / OPL3 mode: ports, credits, how it was checked, what it costs |
| [`docs/leds.md`](leds.md) | What the ten-segment LED bar shows in each mode |
| [`docs/rom-emulation.md`](rom-emulation.md) | How the card serves expansion ROMs from its eight slots |
| [`docs/ls3-rom-commands.md`](ls3-rom-commands.md) | What TFM's LambdaSpeak III ROM sends, decoded command by command -- the compatibility reference |
| [`docs/futureos.md`](futureos.md) | FutureOS from the card's own slots (fast ROM select, `QS`), the card as its Vortex drive E, the gotchas, and `tools/fosroms.py --card` for older firmware |
| [`docs/allophone-mapping.md`](allophone-mapping.md) | How SP0256-AL2 allophones are spoken in the DECtalk voice |

**How it works**

| | |
|---|---|
| [`docs/board.md`](board.md) | The rev 3 board: pin assignment, parts list, every circuit, cost against LambdaSpeak 3 |
| [`docs/bring-up.md`](bring-up.md) | **Building a card**: solder a stage, test it, then the next -- and how the first rev 3 card did |
| [`docs/pio-primer.md`](pio-primer.md) | PIO explained from this repository's own bus programs |
| [`docs/flash-and-the-bus.md`](flash-and-the-bus.md) | Writing flash while the CPC is fetching instructions from the card |
| [`docs/read-triggered-handshake.md`](read-triggered-handshake.md) | How a CPC read advances the card's reply |
| [`sp0256/README.md`](../sp0256/README.md) | The SP0256-AL2 emulation, and the standalone harness |
| [`sp0256/vendor/README-VENDOR.md`](../sp0256/vendor/README-VENDOR.md) | Where the vendored SP0256 core comes from, and its licence |
| [`docs/upstream-sp0256-sustain.md`](upstream-sp0256-sustain.md) | The SP0256 halt-to-silence report, filed upstream as GmEsoft PR #10 |
| [`emu/traces/README.md`](../emu/traces/README.md) | Real floppy controller traces the emulated one is tested against |

**Hardware design files**

| | |
|---|---|
| [`hardware/README.md`](../hardware/README.md) | The KiCad schematic and netlist |
| [`hardware/OPENING-THIS.md`](../hardware/OPENING-THIS.md) | Opening the project in KiCad |
| [`hardware/conventions.md`](../hardware/conventions.md) | Conventions carried over from Perfect Paul II |
| [`kicad/README.md`](../kicad/README.md) | The first-draft Core2350B footprint, superseded by `hardware/lib/ls4.pretty/` |
| [`docs/obsolete/`](obsolete/) | **Obsolete:** the rev 1 and rev 2 boards, and the prototype's bring-up log |

**Testing, history and licence**

| | |
|---|---|
| [`docs/evening-tests.md`](evening-tests.md) | Test lists run on the rev 2 prototype in the 464, ending with the full regression pass of 2026-11-04, and the 6128 run of 2026-11-06 |
| [`docs/blog/2026-10-03-let-the-challenge-begin.md`](blog/2026-10-03-let-the-challenge-begin.md), [`docs/blog/2026-10-16-halftime-it-speaks.md`](blog/2026-10-16-halftime-it-speaks.md), [`docs/hackaday-final-log.md`](hackaday-final-log.md) | The RetroChallenge blog posts and Hackaday log, as written at the time |
| [`LICENSE-NOTE.md`](../LICENSE-NOTE.md) | What is and is not in this repository, and why |

## Status

**Everything below was developed and tested on the rev 2 prototype in a CPC
464,** which passed a full regression pass on 2026-11-04 and 2026-11-05
([`docs/evening-tests.md`](evening-tests.md)), and a 6128 on 2026-11-06
with the 664/6128 build -- below, under the disc drive. **The first rev 3
card passed the same regression pass on 2026-11-27** -- speech software and
games, Amdrum, PlayCity, MIDI out and in, the flash disc library, Parados,
the vector head, CPC Lisp from the card's ROM slots, and the demo disc on
**BASIC 1.0** ([`docs/bring-up.md`](bring-up.md)); the Vortex drive, a real
DDI-1 beside it, and FutureOS on 2026-11-27; and on 2026-11-28 a **664** and a
**6128** with their own drives, the card as the second drive under VDOS 2.11
(and FutureOS on the 6128), CP/M Plus on the 6128
([`docs/disc-emulation.md`](disc-emulation.md), *Which setup do you have?*).
The firmware is the same for both boards. The stages are in the order they were built.

**Stage 1: SP0256-AL2 emulation — working**, verified first by rendering all
64 allophones on a PC. [`sp0256/`](../sp0256/) holds the emulation and the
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
[`docs/ls3-rom-commands.md`](ls3-rom-commands.md).

**Stage 3: Amdrum — working.** Every write to `&FFxx` is one PCM sample, and
the card applies it from the bus interrupt the instant it arrives, because
the sample *is* the output and there is no buffer to be late into.

**Stage 4: DECtalk — working.** [`firmware/`](../firmware/) is the combined
target: the SP0256, the CPC bus, Amdrum and DECtalk in one image. **DECtalk is
not vendored here** -- the core carries proprietary notices from DEC, Fonix
and Force -- so the build points at your own DECtalkMini checkout; see
[Building and flashing](firmware.md).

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
[`docs/allophone-mapping.md`](allophone-mapping.md). LambdaSpeak 3 came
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
was EEPROM bandwidth. [`docs/stage5-lambdadrum.md`](stage5-lambdadrum.md)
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
[`docs/rom-emulation.md`](rom-emulation.md) has the details and the
bring-up path. No image is **vendored**: they arrive over USB through the
loader, or from the CPC itself with `|ROMUP`.

**Stage 8: serial mode in full, and MIDI — working.** Serial mode turned out
to be a command language rather than a byte pipe, with an `&FF` escape, a
524-byte cursor-walked buffer, direct and buffered modes and a sixteen-entry
baud table. MIDI needed no subsystem of its own: baud index 6 is 31250 and
the realtime monitor sub-modes are what LambdaSpeak 3 already calls MIDI, so
the work was implementing serial mode properly. What is new is that at MIDI
baud, incoming notes play LambdaDrum samples directly, with the CPC not
involved. [`docs/serial-and-midi.md`](serial-and-midi.md).

**Stage 9: the card's own expansion ROM, and flash that waits its turn.**
73 RSX commands at the time (76 now) in `rom/lsairom.asm`, all of them in
[`docs/rsx-commands.md`](rsx-commands.md), including two polyphonic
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
[`docs/flash-and-the-bus.md`](flash-and-the-bus.md) has the four bugs
that taught it and what it means for disc emulation. The demo disc is
`disk/lambdaspeak-ai.dsk` and `.hfe`, both committed so it runs without a
toolchain; [`disk/README.md`](../disk/README.md) lists what is on it.

**Letter-to-sound for the SP0256 — working.** English text spoken in the
SP0256 voice with **neither the DK'tronics nor the SSA-1 ROM fitted**, which
was the reason to want it: before this, their `|SAY` was the only way.
`sp0256/src/nrl.c` implements the NRL rules (US Naval Research Laboratory,
Elovitz et al., 1976), written fresh rather than extracted from Amstrad's 1985
driver, because this repository carries no third-party binaries beyond the
GPL SP0256 core in `sp0256/vendor/`, which includes the SP0256-AL2 mask ROM
image -- see [`LICENSE-NOTE.md`](../LICENSE-NOTE.md). It lives in the firmware, so it works
from BASIC with no ROM at all: `&D0 &40 0`, the text and a carriage return
speak it, and `&D0 &41 0` hands the allophones back instead. The ROM wraps the
two as `|SPO` and `|PHON`. (They were `&E8` and `&E9` until 2026-11-05, when
the card gave LambdaSpeak 3 its own bytes back --
[`docs/ls3-rom-commands.md`](ls3-rom-commands.md).) `sp0256/host/say_rules` runs the rules on a PC.

**Six more AY channels — PlayCity, playing on the 464.**
On video: [the feature test](https://youtu.be/MEFUrOFwrFc), and
[ReSeT #10 — the author's own music disc — on a 464 with Revaldinho's RAM
expansion](https://youtu.be/uOQfZ--aUxk).
[`sp0256/src/psg.c`](../sp0256/src/psg.c) is the sound chip and
[`playcity.c`](../sp0256/src/playcity.c) the board: two PSGs, the CTC channel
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
against a 10.25 µs budget. [`docs/playcity.md`](playcity.md) has all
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
[`docs/disc-emulation.md`](disc-emulation.md) has how to use it and how it
was got working. The CPC 664 and 6128 have a controller built in, so they run a
firmware build of their own (`-DCPC_664_6128=ON`, see [`firmware.md`](firmware.md)):
it never answers the built-in controller's ports (`&FB7E`) or ROM 7, its drive is
a Vortex F1-S/D at `&FBF6` beside the machine's own (since 2026-11-13), and the
flash disc library is off. **A 6128 ran it on 2026-11-06** ([on video](https://youtu.be/BUJfYy5Dpf0)) and passed everything tried: Star Wars
from the machine's own drive (a Gotek) with the card on the bus, `SAVE` and
`LOAD` on a real disc, CP/M Plus from system disc 1 -- the 128K bank switching
-- the vector head, Roland in Space in SSA-1 and DK'tronics mode, the Arkos
PlayCity player, `|BIGCLOCK`, MIDI (`|MIDIPIANO`, TRACKER), LambdaDrum, `SEQ`
and Amdrum; `|FLASHDISCS` says there are no flash discs in this firmware. The
first rev 3 card passed in a 664 and a 6128 on 2026-11-28: VDOS 2.11 with the
card as its Vortex drive beside the machine's own, FutureOS with the card as
drive E on the 6128, CP/M Plus on the 6128 -- and `DSKCOPY` writing a disc
from the card's drive onto a real 3" disc. FutureOS does not start on the 664
yet ([`known-issues.md`](known-issues.md)).

**What the image uses**, as built on 2026-11-05:

| | |
|---|---|
| Flash | 898 KB of the module's 16 MB, 388 KB of it DECtalk's dictionary |
| RAM | 417 KB of 520 KB, 128 KB of it the eight ROM slot mirrors |
| PSRAM | 2 MB and 24 bytes of the module's 8 MB: the drive's disc (1 MB), the disc's bookkeeping, and a staging area for disc uploads into flash (1 MB). On a 2 MB module only the staging area's last 24 bytes would fall off the end, and only a disc image within 24 bytes of 1 MB reaches them |
| Flash for discs | 54 slots of 256 KB from 2.24 MB, below the ROM slots and the drum store |
| Flash for samples | the top 128 KB, LambdaDrum's sample store |

**The board is rev 3, and it is ready to build.** Its gerbers, bill of
materials and schematic are in [`hardware/`](../hardware/), exactly as the
tested cards were made. [`docs/board.md`](board.md) describes it circuit
by circuit, and [`docs/bring-up.md`](bring-up.md) builds one in stages,
testing each before the next. The first rev 3 card was built on 2026-11-27
and passed every stage and the full regression pass.

Rev 1 (ordered, never built) and rev 2 (the prototype the firmware was
developed on) are obsolete. What they were and why rev 3 replaced them is in
[`docs/obsolete/`](obsolete/), and each revision's artwork is at its git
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
[`docs/board.md`](board.md#against-lambdaspeak-3).

## Wanted next

The open list -- the setups still to test (the CPC Plus machines, the second
Core2350B chip set), FutureOS on a 664, and the parked bugs such as
`|BIGCLOCK`'s 00 hour -- is [`known-issues.md`](known-issues.md).

## Running it without hardware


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

## Reading the PIO

[`docs/pio-primer.md`](pio-primer.md) explains what PIO is and how the
programs here work, taught from `cpc_bus.pio` and `rom_emu.pio` rather than
from toy examples -- including why the CPLD disappears, why the address and
data buses must be consecutive, and the shift trick that lets PIO build a
memory pointer with no arithmetic.
