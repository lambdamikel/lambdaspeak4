# Known issues, and what is still to test

As of version 1.0 (2026-11-27). Nothing here stops the card from doing its
job; these are the rough edges we know about, and the setups nobody has tried
yet. If you try one of them, we would love to hear how it went.

## Known issues

* **`|BIGCLOCK` sometimes shows the hour as 00 while the card is speaking**,
  with the minutes and seconds right, then corrects itself. A clock read
  races the speech. It is cosmetic, and probably the same bug as a rare
  glitch in FutureOS's desktop clock (a wrong day or month for a moment),
  seen on the prototype. Both are parked for now.
* **The demo disc's `PIANO` and `GHOST` overwrite part of the DR-660 drum
  kit.** They store their samples in pages 140-171 and 180-247 of the
  sample store, and the DR-660 kit fills pages 1-193: `PIANO` costs it the
  crash and cymbal, `GHOST` the cymbal. Reload the kit afterwards with the
  loader's *Drum kit* tab, CPC off.
* **VDOS and CPC Lisp don't mix.** VDOS assumes BASIC: under CPC Lisp as ROM
  0 its 50 Hz ticker overwrites `&AC01`-`&AC06` and `&BF00`, and its `CAS
  CATALOG` wants 4 KB where Lisp lends 2. Use VDOS from BASIC, or Lisp with
  AMSDOS or Parados ([`disc-emulation.md`](disc-emulation.md), *The Vortex
  drive*).
* **The MP3 module never answers.** The YX5300 obeys every command but
  sends nothing back, so `MP3ASK` on the demo disc reads 0 bytes. That is the
  module, not the card.
* **One program at a time on the USB port.** Close the terminal before you
  start the loader, or the two steal each other's replies.
* **The loader doesn't know CPC Lisp's ROMs by name.** It shows them as "an
  image this tool does not recognise". Harmless.
* **The MIDI IN socket's shield pin is grounded,** which the MIDI standard
  leaves open. No card so far has hummed because of it; if yours does with a
  mains-earthed synth on MIDI IN, clip pin 2 off the `J6` socket before
  soldering it ([`board.md`](board.md), *MIDI*).
* **The Core2350B's own LED flickers along with the SSA1 segment** of the
  LED bar: they share a pin. That is normal.
* **A real DDI-1 and the card's Vortex drive work one at a time** on a 464
  (tested 2026-11-27). They coexist on the bus, but VDOS and the DDI-1's DOS
  share command names and both take over `CAT`, `LOAD` and `SAVE`, so
  whichever starts last owns the disc. Arm VDOS at a ROM below 7 (never
  `|VORTEX`, which puts it at 7 beside the DDI-1's ROM) and switch with
  `|ROMNUM,<slot>,255` or `|ROMNUM,<slot>,<number>` and a reset
  ([`disc-emulation.md`](disc-emulation.md), *A real DDI-1 beside the card's
  Vortex drive*). Copying between the two drives goes through the PC.
* **The 664/6128 firmware has no flash disc library**, and never answers ROM
  7 (the machine's own AMSDOS owns it). Its drive is a Vortex drive loaded
  from the PC ([`two-firmwares.md`](two-firmwares.md)).

**Parked, minor:** the DK'tronics voice sometimes starts a little raspy; one
load from FutureOS's drive E failed quietly on the prototype, very likely one
of the faults fixed on 2026-11-19 and 20, and has not happened again; and a race in how the disc controller borrows the card's
speech ports, found by reading the code, could stall the card in DK'tronics
modes but has never been seen to.

## Still to test

* **FutureOS on a 464 with a real DDI-1 and the card's Vortex drive**, using
  both drives at once (A and E). Proven on a 6128 with its own drive; the
  464 with a DDI-1 should be the same.
* **VDOS 2.11 on a 664 or 6128**, with the 664/6128 firmware.
* **Any CPC 664.** It has the 6128's disc controller and AMSDOS, so the
  664/6128 firmware is meant for it.
* **The CPC Plus machines**, the 464 Plus and 6128 Plus.
* **Rev 3 in a 6128**, and FutureOS and CP/M on rev 3. All passed on the rev 2
  prototype, and the firmware is the same. (The Vortex drive passed on rev 3
  on 2026-11-27.)
* **The Core2350B's second chip set**, XMC flash and AP Memory PSRAM
  ([`board.md`](board.md), *Choosing the module*). Watch the flash writes:
  ROM and disc uploads, and settings surviving a power cycle.
* **Firmware built from the current DECtalkMini** (commit `2e30133`). It
  compiles cleanly ([`firmware.md`](firmware.md)), but the cards so far run
  firmware built from an earlier copy.
