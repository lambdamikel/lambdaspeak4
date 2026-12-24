# What is and is not in this repository

## DECtalk is not here

The DECtalk speech core is **not vendored**, in any form: no sources, no
dictionary, no built `.uf2`. Those files carry proprietary notices from
Digital Equipment Corporation, Fonix and Force Computers, and they are not
ours to redistribute.

`firmware/` builds against your own checkout of
[DECtalkMini](https://github.com/dectalk/DECtalkMini) and refuses to
configure without one:

```sh
cmake -S firmware -B firmware/build -DDECTALKMINI_PATH=/path/to/DECtalkMini
```

Everything in `firmware/` is our own code — the core 1 task, the flash
stores, the UART and LED layers. Nothing in it originates with DECtalk.

## Third-party ROMs are not here either

The card serves its own expansion ROM: `rom/lsairom.asm` is the source and
`roms/LSAI.ROM` the built image, both ours and GPL-3. Third-party images, such
as TFM's LambdaSpeak III RSX ROM (`LS3.ROM`), are not in this repository.
Every image is uploaded into flash rather than built in — with
`tools/romloader.py` (the console's `ROM` command), or over the protocol with
`&F6`, which is what `|ROMUP` uses from the CPC — so a slot can be replaced
without rebuilding. See [`docs/rom-emulation.md`](docs/rom-emulation.md).

## What is vendored

`sp0256/vendor/` holds GmEsoft's SP0256-AL2 emulation (GPL-3.0), whose LPC
engine derives from Joe Zbiciak's Intellivoice emulator in jzIntv
(GPL-2.0-or-later). Both are compatible with this project's GPL-3, and the
provenance and our four local changes are documented in
[`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md).

`sp0256/src/opl3.c` and `opl3.h`, the FM synthesis of the AdLib/OPL3 mode, come
from WacKEDmaN's [Ultraboost](https://github.com/WacKEDmaN/Ultraboost), which
follows Aaron Giles's [ymfm](https://github.com/aaronsgiles/ymfm). They are
**BSD 3-Clause**, not GPL-3: copyright (c) 2026 WacKEDmaN, copyright (c) 2021
Aaron Giles. The full text and the list of our changes are at the top of
`opl3.c`. Whoever hands out a built `.uf2` has to send that notice with it.

## Third-party data

A few files carry other people's music or sound, included as test and demo
material. They are **not** covered by this repository's GPL-3; their rights
stay with their owners, and each is already published where it came from:

| file | what it is | from |
|---|---|---|
| `disk/pcm/GHOST1.WAV`, `GHOST2.WAV` | the *Ghostbusters* sample, as raw 8-bit PCM in two halves | `GHOSTBUS.WAV` on the LambdaSpeak 1 and 3 sample disc, [`cpc/samples/samples.dsk`](https://github.com/lambdamikel/LambdaSpeak) |
| `disk/asm/ALF.BIN` | the *ALF* theme as a General MIDI song, in the Ultimate MIDI Card's format | `PLAYBCK1.dsk`, converted from `ALF.MID`, in [BluePillCPC](https://github.com/lambdamikel/BluePillCPC) |
| `emu/traces/reset10.txt.xz`, `emu/traces/reset10-mame.wav` | a bus trace of the PlayCity music in *ReSeT #10*, and MAME's rendering of it | the ReSeT #10 disc magazine, played under MAME |

(The SP0256-AL2 mask ROM image in `sp0256/vendor/` is covered under *What is
vendored*.)

## Everything else

GPL-3, matching LambdaSpeak 3. See [`LICENSE`](LICENSE).
