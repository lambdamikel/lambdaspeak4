# What is and is not in this repository

## DECtalk is not here

The DECtalk speech core is **not vendored**, in any form: no sources, no
dictionary, no built `.uf2`. Those files carry proprietary notices from
Digital Equipment Corporation, Fonix and Force Computers, and they are not
ours to redistribute.

`firmware/` builds against your own checkout and refuses to configure
without one:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DDECTALKMINI_PATH=/path/to/DECtalkMini
```

Everything in `firmware/` is our own code — the core 1 task, the flash
stores, the UART and LED layers. Nothing in it originates with DECtalk.

## TFM's RSX ROM is not here either

The expansion-ROM emulation houses TFM's LambdaSpeak III RSX ROM, which is
third-party. The image is uploaded into flash over the protocol (`&F6`)
rather than built in, which also means it can be replaced without
rebuilding. See [`docs/rom-emulation.md`](docs/rom-emulation.md).

## What is vendored

`sp0256/vendor/` holds GmEsoft's SP0256-AL2 emulation (GPL-3.0), whose LPC
engine derives from Joe Zbiciak's Intellivoice emulator in jzIntv
(GPL-2.0-or-later). Both are compatible with this project's GPL-3, and the
provenance and our two local fixes are documented in
[`sp0256/vendor/README-VENDOR.md`](sp0256/vendor/README-VENDOR.md).

## Everything else

GPL-3, matching LambdaSpeak 3. See [`LICENSE`](LICENSE).
