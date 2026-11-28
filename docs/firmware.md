# Building and flashing the firmware

Run these from the repository's top directory. The top-level README's
*Getting started* has the same steps from a fresh machine, packages included.

The firmware needs the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
2.3.0 or later (for `hardware_psram`), found through `PICO_SDK_PATH`, an Arm
GCC toolchain (`arm-none-eabi-gcc`), and a checkout of
[DECtalkMini](https://github.com/dectalk/DECtalkMini) -- the directory holding
its `src/` and `include/`. It vendors none of DECtalk, because the core is not
ours to redistribute — see [`LICENSE-NOTE.md`](../LICENSE-NOTE.md). The tools
below assume Linux: `/dev/ttyACM*`, an automounter, `stty`.

**Which DECtalkMini.** Its default branch, `dectalk-develop`. The firmware
builds cleanly against a fresh clone of it (commit `2e30133`, 2026-11-24,
still the branch's head on 2026-11-28), and **that build has run on the first
rev 3 card** in a 464 on 2026-11-28: the greeting, the console self-test `h`,
DECtalk (`|SAY`, `DECTALK`), the SSA-1 voice (`HELLO`), Roland in Space in
DK'tronics mode, and PlayCity under the SP0256 (`PCSPO`) -- all sounding as
the earlier builds did.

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
Vortex disc goes in from the PC with `tools/dskloader.py`). It was VDOS
2.11's drive on a 664 and a 6128 on 2026-11-28, and FutureOS's drive E on a
6128 (2026-11-17, and again with the first rev 3 card on 2026-11-28).
[`docs/two-firmwares.md`](two-firmwares.md) explains why there are two builds and how to move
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
