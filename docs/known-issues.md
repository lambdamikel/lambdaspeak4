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
* **VDOS gets in the way of games and of CPC Lisp.** VDOS assumes BASIC, and
  its 50 Hz routine keeps running whatever runs instead, `|AMSDOS` or not:
  under CPC Lisp as ROM 0 it was seen overwriting `&AC01`-`&AC06` and
  `&BF00`, and its `CAS CATALOG` wants 4 KB where Lisp lends 2. On the 664
  on 2026-11-28, Roland in Space, run from the 3" drive after `|AMSDOS`,
  hung right after its speech while the CPC went on selecting VDOS's ROM 50
  times a second; with VDOS switched off it ran. So **switch VDOS off to run
  a game or Lisp** -- `|ROMNUM,<its slot>,255` and a reset, and back on with
  its number -- and use it for what it is for: the card's Vortex drive from
  BASIC, and fetching `DSKCOPY` ([`disc-emulation.md`](disc-emulation.md),
  *The Vortex drive*).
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
* **The 664/6128 firmware has no flash disc library**, and never answers ROM
  7 (the machine's own AMSDOS owns it). Its drive is a Vortex drive loaded
  from the PC ([`two-firmwares.md`](two-firmwares.md)), so under VDOS its
  discs must be in the **Vortex format**: an Amstrad-format disc gives VDOS a
  read error (*Lesefehler*). `tools/mkvortex.py` builds a Vortex disc, and
  `disk/lambdaspeak-ai-vortex.dsk` is the demo disc in that format.
* **FutureOS does not start on a 664** (2026-11-28): a black screen at
  power-up, with Revaldinho's card on switches on, off, off, off. The same
  664 and card run BASIC, VDOS 2.11 and the demo programs, and the card was
  answering FutureOS's ROM scan, so it looks like a FutureOS or RAM-card
  setting for the 664. Not looked into yet ([`futureos.md`](futureos.md)).

**Parked, minor:** the DK'tronics voice sometimes starts a little raspy; one
load from FutureOS's drive E failed quietly on the prototype, very likely one
of the faults fixed on 2026-11-19 and 20, and has not happened again; and a race in how the disc controller borrows the card's
speech ports, found by reading the code, could stall the card in DK'tronics
modes but has never been seen to.

## Still to test

* **The CPC Plus machines**, the 464 Plus and 6128 Plus.
* **Rev 3 in a 6128**, VDOS 2.11 on a 6128, and CP/M on rev 3. The 6128 and
  CP/M passed on the rev 2 prototype, and the firmware is the same. (The
  Vortex drive and FutureOS passed on rev 3 on 2026-11-27, and a 664 with
  VDOS 2.11 on 2026-11-28.)
* **The Core2350B's second chip set**, XMC flash and AP Memory PSRAM
  ([`board.md`](board.md), *Choosing the module*). Watch the flash writes:
  ROM and disc uploads, and settings surviving a power cycle.
* **Firmware built from the current DECtalkMini** (commit `2e30133`). It
  compiles cleanly ([`firmware.md`](firmware.md)), but the cards so far run
  firmware built from an earlier copy.
