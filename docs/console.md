# The USB console and the loader


The card carries a console on its USB serial port. It is the main way to see
what the hardware is actually doing, and it costs the bus nothing — the read
is non-blocking, polled from the same loop that services the CPC.

## Connecting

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

## Commands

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
| `GO` | the card is the disc drive (on/off). Remembered in flash, on by default; the 664/6128 build answers only at the Vortex pair -- see [`firmware.md`](firmware.md). It lends &FAEE/&FBFE to the controller only while the CPC is using the drive |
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
| `M` | the PSRAM found at boot: its size, the chip's read-ID, and the disc in the drive; then how much of the heap and of core 1's stack DECtalk has used. Only a report, so any time is fine |
| `OPT` / `OPX` | the OPL3 without the CPC: play the Canon, stop -- [`adlib.md`](adlib.md) |
| `OPS` / `OPL` | its load, lost writes and missing samples since the last `OPS`; hold all 36 operators, the worst case |
| `OP0` / `OP1` | ignore or take writes to `&FFC4`-`&FFC7`, until the next power-up |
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

## The loader: ROMs, flash discs and drum kits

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

## Three worth knowing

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
