# LambdaSpeak 4 (working title)

Modernising **[LambdaSpeak 3](https://github.com/lambdamikel/LambdaSpeak3)** for
the Amstrad / Schneider CPC: same capabilities, far less hardware.

The plan, in short:

| LambdaSpeak 3 | LambdaSpeak 4 |
|---|---|
| ATmega644 + XC9572 CPLD | one **RP2350B** (48 GPIO; board 1 uses a Waveshare Core2350B, 16 MB flash, **8 MB PSRAM**) |
| Epson S1V30120 on a mikroBUS click board | **DECtalk Mini** on the same RP2350 |
| Optional real SP0256-AL2 | **emulated** SP0256-AL2 |
| CPLD decode + data latch | **PIO** — the CPLD disappears |
| PCM, SP0256 and Epson mixed in an op-amp | **mixed digitally**, one PWM output |
| 128 KB EEPROM sample store | **the top 128 KB of the module's flash** |
| — | **ROM emulation** for the RSX ROM, on the same chip |

MP3 module, RTC and the UART carry over unchanged — the MP3 module is driven
through serial mode, as it was. MIDI in and out share that UART, needing only an optocoupler and two
resistors -- no breakout board.

## Status

**Stage 1: SP0256-AL2 emulation — working**, verified by rendering all 64
allophones on a PC.

**Stage 2: CPC interface — working on real hardware.** The `&FBEE`
control-byte dispatcher reproduces LambdaSpeak 3's documented READY/BUSY
indicators, and the PIO bus interface has been running on a CPC 464 since
board 1 arrived. This paragraph said "no CPC has seen it" for rather longer
than it was true.

**Stage 3: Amdrum — routing working.**

**Stage 4: DECtalk — building and linking.** [`firmware/`](firmware/) is the
combined target: SP0256, the CPC bus, Amdrum and DECtalk in one image.

**Disc emulation — working, on a CPC 464 with no disc interface fitted.**
The card is a uPD765 floppy controller and a drive: AMSDOS or Parados runs
from one of its ROM slots as ROM 7, and `CAT`, `LOAD`, `RUN` and `SAVE` all
work against a disc image in its PSRAM. It keeps **54 discs in its own flash**
and swaps them in and out of the drive (`|LOADFLASHDISC,n`,
`|SAVEFLASHDISC,n`, `|FLASHDISC`, `|FLASHDISCS`, `|ERASEFLASHDISC,n`, or the
loader's *Flash discs* tab); a power cut reloads the disc the drive held. D4 and D5 are the drive's
READ and WRITE lights, and the bytes go past on the LED bar.
[`docs/disc-emulation.md`](docs/disc-emulation.md) has how to use it and how it
was got working. The CPC 664 and 6128 have a controller built in, so they will
need a firmware build with this switched off -- not made yet.

| | |
|---|---|
| Flash | 873 KB of the module's 16 MB, 388 KB of it DECtalk's dictionary |
| RAM | 367 KB of 520 KB, 128 KB of it the eight ROM slot mirrors |
| PSRAM | 8 MB: the drive's disc (1 MB) and a staging area for uploads into flash (1 MB) |
| Flash for discs | 54 slots of 256 KB from 2.24 MB, below the ROM slots and the drum store |

[`sp0256/`](sp0256/) remains the standalone harness, and still builds on its
own for a plain Pico 2.

**DECtalk is not vendored here** -- the core carries proprietary notices from
DEC, Fonix and Force. Point the build at your own checkout:

```sh
cd firmware
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DDECTALKMINI_PATH=/path/to/DECtalkMini
cmake --build build
```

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
[`docs/allophone-mapping.md`](docs/allophone-mapping.md). `&ED` is also the
reset default, as it is on LambdaSpeak 3, so SSA-1 software speaks without
being configured first.

**Stage 5: LambdaDrum — working.** Polyphonic PCM sample playback, with the
128 KB EEPROM replaced by the top 128 KB of the module's flash, addressed by
the same page numbers so existing software is unaffected. A 16.16 phase
accumulator replaces the AVR's tick counter, which fixes the pitch: the
legacy `speed` byte could only land on 2500000/n, drifting 59 cents out three
octaves up, where note mode holds a tenth of a cent. Three ways to ask for a
pitch — legacy `&FA`-`&FD`, calibrated Hz `&B0`-`&B3`, and note-plus-velocity
`&B8` against a sample table. Eight voices rather than four, since the limit
was EEPROM bandwidth. [`docs/stage5-lambdadrum.md`](docs/stage5-lambdadrum.md)
has the reverse-engineered protocol and the measurements.

| | |
|---|---|
| Flash | plus 128 KB reserved for samples, at the very top |
| RAM | the mixer and eight voices, under 20 KB |

**Stage 6: the rest of the control-byte table — working.** Voice, volume,
speak rate and flush delay (`&8x`-`&Bx`), the getters and their 255-sync
handshake (`&C9`-`&CF`), the DS3231 clock (`&D1`-`&DD`), serial/UART (`&F1`)
and the sample store's upload, download and erase (`&F5`-`&FE`).
`sp0256/host/proto_test` checks them against what LambdaSpeak 3 documents.

Serial mode is also the MP3 player: the Catalex module is a UART device, so
there is no separate MP3 command group.

**Stage 7: expansion-ROM emulation — working, and the card's whole point.**
The PIO-to-DMA path has been serving a running CPC for weeks; the card carries
**eight** 16 KB slots and answers to any ROM number from 0 to 15. This was going to be a second Pico; it is
not, because the main chip already has A0-A15 and D0-D7 wired for the bus, so
it costs two pins rather than a chip. Answering inside a Z80 memory cycle
leaves no room for a CPU, so the path is PIO to DMA to DMA to PIO and never
touches a core. One small gate on the board supplies
`/ROMEN AND A14 AND A15`, because the CPC asserts `/ROMEN` for lower-ROM
reads too and PIO cannot test three pins at one instant.
[`docs/rom-emulation.md`](docs/rom-emulation.md) has the details and the
bring-up path. The image is **not vendored** -- it is uploaded over `&F6`.

**Stage 8: serial mode in full, and MIDI — working.** Serial mode turned out
to be a command language rather than a byte pipe, with an `&FF` escape, a
524-byte cursor-walked buffer, direct and buffered modes and a sixteen-entry
baud table. MIDI needed no subsystem of its own: baud index 6 is 31250 and
the realtime monitor sub-modes are what LambdaSpeak 3 already calls MIDI, so
the work was implementing serial mode properly. What is new is that at MIDI
baud, incoming notes play LambdaDrum samples directly, with the CPC not
involved. [`docs/serial-and-midi.md`](docs/serial-and-midi.md).

**Stage 9: the card's own expansion ROM, and flash that waits its turn.**
73 RSX commands in `rom/lsairom.asm`, including two polyphonic keyboards —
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

**The board.** [`docs/board.md`](docs/board.md) is the pin assignment and
parts list, with the bring-up order that was actually followed.

**Rev 1 went to the fab on 2026-10-02 and board 1 has been running in a CPC
464 since.** Speech, the four voice modes, the clock, LambdaDrum, the sampler,
MIDI, MP3, PlayCity, eight ROM slots and the expansion ROM all work on it,
with two bodges. [`docs/rev2.md`](docs/rev2.md) lists what rev 2 needs — a Schottky on
`ROMDIS`, a pull-up on the level shifter's `DIR`, and silkscreen — and the
traps that cost time building it. The gerbers as ordered are committed at
`6d308fd`.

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

The boot greeting now doubles its sung "LambdaSpeak A I ready" on the chips,
in chords over a bass; console `C` plays it on demand. Then the SP0256-AL2
says it alone, DECtalk reads the time, and the gong ends it -- one voice at a
time.

**A full regression pass on 2026-11-04** -- speech software and games, Amdrum,
PlayCity, MIDI, the flash disc library, Parados, and every program on the demo
disc on **BASIC 1.0** -- passed on the 464. The list, and what each test
needs, is at the end of [`docs/evening-tests.md`](docs/evening-tests.md).
Every RSX the ROM adds is in [`docs/rsx-commands.md`](docs/rsx-commands.md).

## What it replaces

Costed from both bills of materials, at what each takes to build today:

| | LambdaSpeak 3 | LambdaSpeak 4 |
|---|---:|---:|
| board parts | $80.78 | ≈ $20 |
| off-board modules | $42.00 | $7.00 |
| PCB | $10.00 | $10.00 |
| **total** | **≈ $133** | **≈ $37** |

Five parts account for nearly all of it — the **SP0256-AL2** at ~$50, the
**Epson S1V30120** TTS board at ~$35, an ATmega644P, an XC9572 CPLD with its
PLCC-84 socket, and a 25LC1024 EEPROM. **About $103 of silicon, replaced by
one $5 module.** A single vintage SP0256 now costs more than an entire
LambdaSpeak 4, which is the best argument there is for emulating it.

The detail, and what to trust in it, is in
[`docs/board.md`](docs/board.md#against-lambdaspeak-3).

## Wanted next

**Disc emulation is the next piece of work**, agreed 2026-10-29, and **tier
2** — a real uPD765 at `&FB7E`, with the user's own AMSDOS or Parados in a
ROM slot, so that software driving the controller directly works.

Two thirds of it exist and are verified without hardware.
[`dsk.c`](sp0256/src/dsk.c) reads `.dsk` and `.edsk` images, checked against
every one of the 107 CPC images on this machine.
[`upd765.c`](sp0256/src/upd765.c) is the controller, built from a
*measurement* of what AMSDOS and Parados actually ask a real one for — seven
commands, not the nine that were guessed — and tested by replaying those
captures: **53,698 comparisons, 0 failures**, including the Main Status
Register at every single access.

What remains needs the card: wiring it to the bus runs `pio0` out of state
machines, and the way out reworks a read path where every fault so far has
lived. [`docs/disc-emulation.md`](docs/disc-emulation.md).

The rest of this section is a list rather than a plan.

### `|SAYSPO, "This is the navy text to speech"`

`&ED` and `&EC` take allophone **bytes**, so the CPC has to spell everything
out in SSA-1 codes. The want is an RSX that takes English and has the
emulated SP0256 say it — and the point is that **neither the DK'tronics nor
the SSA-1 ROM should be needed**. Their `|SAY` is the only way to do this
today, and needing one of those ROMs fitted rather defeats emulating the
chip.

The algorithm is the **NRL letter-to-sound rules** (US Naval Research
Laboratory, Elovitz et al., 1976) — the same rules the 1985 Amstrad driver
implements, and the standard way English becomes SP0256 allophones.

**The rules have to be written fresh, and that is deliberate.** A CPC
program of Michael's already does this, but by *extracting* Amstrad's 1985
SSA-1 driver — relocating it, patching a `JP` over the routine that fed the
chip, and calling its rule engine as a subroutine. That works, and it is
third-party code. This repository carries no third-party binaries at all:
the same rule that keeps the DECtalk core and TFM's RSX ROM out of it, see
[`LICENSE-NOTE.md`](LICENSE-NOTE.md). The NRL report is a US Government
work, so the *rules* are free to reimplement; the 1985 *binary* is not.

**Where it lives is open.** In the firmware it costs the CPC nothing and
works from BASIC with no ROM fitted; in the RSX ROM the rule table sits in
the CPC's own memory and the firmware stays a speech engine.

None of this touches DECtalk, which has letter-to-sound rules of its own and
has always taken plain text.

## Building and flashing

The firmware needs a DECtalkMini checkout; it vendors none of it, because the
DECtalk core is not ours to redistribute — see
[`LICENSE-NOTE.md`](LICENSE-NOTE.md).

```
cmake -S firmware -B firmware/build -DDECTALKMINI_PATH=/path/to/DECtalkMini
cmake --build firmware/build -j8          # -> firmware/build/lambdaspeak4.uf2
```

Flashing needs no button, no `sudo` and no `picotool`:

```
./tools/flash.sh                          # or: ./tools/flash.sh other.uf2
```

It opens the USB serial port at 1200 baud, which the Pico SDK treats as
"reboot into BOOTSEL", waits for the mass-storage device and copies the UF2 in.
That works whatever is already flashed, which is why it beats the firmware's
own `BL` command. **`picotool` is not usable here** — it wants `sudo` for both
the serial and the BOOTSEL device, and the mass-storage copy needs no
privileges at all.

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
                               #   a model of Parados's own access routines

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

**Commands are single keys and need no Enter.** Three are spelled out —
`BL`, `KIT` and `ROM` — and those want their letters within a second of each
other. They are spelled out on purpose: a stray `R` on this port would
otherwise start a 16 KB transfer and sit waiting for data nobody is sending,
on a loop that is also servicing the CPC bus.

### Commands

| key | what it does |
|---|---|
| `d` | bus dump: the status byte, every read state machine's PC and FIFO levels, counters, and the `/IORQ`-`/RD`-`/WR` pull probe |
| `h` | replay Roland in Space's three-read detection handshake, in all four speech modes, without the CPC |
| `c` | re-arm the speech-port trace (`d` dumps it) |
| `a` | audio probe: the mixer's sources and peak levels |
| `C` | the PlayCity ready sequence — the greeting's sung melody doubled on the chips, with chords and bass. It drives `playcity_bus_write()` directly, so it tests the decode, both chips and the mixer without the CPC |
| `o` | cycle the SP0256 release tail: sustain-until-next-allophone (what the real chip does), silence, 300 ms, 900 ms |
| `v` | cycle the `&ED`/`&EC` allophone timing: `PAUSES` (default), `FULL` (native lengths), `NONE` (DECtalk chooses) |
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
| `GO` | the card is the disc drive (on/off). Remembered in flash, on by default -- see the 664/6128 note above. It lends &FAEE/&FBFE to the controller only while the CPC is using the drive |
| `DSK` | `DSK<4-byte length><bytes>`: a `.dsk` straight into the drive (PSRAM) — `tools/dskloader.py` drives this |
| `LL` | the flash disc library: which disc is in the drive, the job running, what the card is waiting on before it may erase, and every used slot |
| `LG`/`LW`/`LX` | `LG<n>` puts flash disc n in the drive, `LW<n>` saves the drive into slot n (`0`: back where it came from), `LX<n>` erases slot n |
| `LS` | `LS<slot><length><label length><label><bytes>`: a `.dsk` straight into a flash slot — `tools/dskloader.py --slot` and the loader's disc tab drive this |
| `LR` | `LR<slot>`: a disc back to the PC as hex lines, `LR` 0 the drive's working copy — `tools/dskloader.py --get` and the disc tab's *save to the PC…* drive this |
| `Y` / `Z` | dump / re-arm the execution trace: the last 8192 addresses the CPC fetched from our ROMs, with ROM selects, ROM enables, controller writes and interrupt acknowledges interleaved. How the disc bug was found |
| `M` | probe the PSRAM: GP47 into its QMI CS1 function, read-ID, and report the size. Needs the CPC off, since it leaves the bus for the duration |
| `BL` | reboot into BOOTSEL — `tools/flash.sh` prefers the 1200-baud touch, which works whatever is already flashed |

**Any flash write stops the card speaking, and it is loud enough to be
mistaken for a bug.** `ld_rom_write()` and `ld_store_write()` call
`multicore_lockout_start_blocking()`, and core 1 is DECtalk — so each erase
and program parks the speech core for tens of milliseconds. A 16 KB ROM is
four of those. Uploading one during the boot greeting chops it audibly, which
once got diagnosed as a firmware regression and cost half an hour of
bisecting a change that was innocent. The same applies to `&FE`/`&F9` sample
uploads and `KIT` from the console.

So: let the card finish talking before writing its flash. `'a'` on the
console reports `dectalk ring: 0 queued` and a zero peak when it is quiet,
which is what a tool should wait for. `tools/romloader.py` does: it polls
`'a'` and refuses the upload, rather than chopping the speech, if the card is
still busy.

### The loader: ROMs, flash discs and drum kits

`tools/romloader.py` is a Tkinter window over the USB console, for the jobs
that are tedious by hand: what each of the eight ROM slots holds and answers
to, the 54 flash discs and the drive, and the drum kit in the sample store.

```
tools/romloader.sh [port]        # checks tkinter and pyserial first, then starts it
python3 tools/romloader.py [port]
```

Three tabs, one card: **ROM slots**, below, then **Flash discs** and **Drum
kit**. The port box and *Rescan* at the top serve all three, and everything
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

The image choices are `empty`, one per image found in the sibling repos —
`head`, `ls3`, `dk` — and `file…`, which asks for any 16 KB CPC ROM on disk.
An image that is not there is left out rather than offered and broken, so
dropping `LSAI.ROM` into `roms/` makes an `lsai` choice appear with no code
change. `roms/README.md` has the paths.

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
AMSDOS and Parados are read straight out of `~/Downloads/CPC SYSTEM ROMS/`'s
zips; `roms/README.md` has the paths. Note that CP/M 2.2's BIOS lives in the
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
DK'tronics software, Roland in Space (both versions, both sides) and the other
speech games, from the LambdaSpeak 3 repo -- and the CP/M 2.2 and CP/M Plus
system discs, then every `.dsk` found in `disk/`, `emu/traces/` and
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

**It reads the card when it opens, and after each of its own jobs.** A disc
changed from the CPC with `|LOADFLASHDISC` shows up the next time the tab
does something, or after restarting the tool -- the ROM tab's *Read card*
button reads the ROM slots only.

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
why the database stores a *list* per fingerprint. It is also why an unnamed
slot has its ROM number locked — moving a number re-sends the image, and
re-sending the wrong one would be worse than not offering the move.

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

Changing the number of a slot that already holds an image re-stores the image
under the new number, because the console only ever stores the two together:
`ROM <slot> <number> <16384 bytes>`. That needs the image, and the card does
not hand one back, so it works when the slot holds a recognised built-in or
one this session put there; otherwise the box is disabled rather than
offering a move it cannot make.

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
| `BL` | reboot into BOOTSEL |

### Three worth knowing

**`s` before blaming anything serial.** It prints the GPIO function select for
GP30/GP31, and that single number is the whole proof: **11** is `UART_AUX` and
works, **2** is `CTS`/`RTS` and silently sends nothing. It needs no module, no
cable and no CPC. MIDI, the MP3 module and the FTDI path all hang off it.

**`h` before blaming a game.** The handshake Roland polls is three reads
inside 25 µs, which is too tight to judge from BASIC and too tight for the
main loop to serve. `h` walks that timeline in firmware and prints what the
CPC would have been handed, so a change to the read path can be checked
without loading anything.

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
