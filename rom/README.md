# rom/

The card's own CPC expansion ROM. `rasm lsairom.asm` writes `../roms/LSAI.ROM`,
which is where `tools/romloader.py` already looks — its `lsai` pulldown entry
lights up as soon as the file exists.

52 RSX commands for everything this card does, and nothing it does not. The
list came out of an evening spent watching TFM's `LS3.ROM` drive this card:
most of it works, but of its 79 commands eleven send bytes we have no case for
and four send bytes we implement as something else. `&E9` is `|CONFON` there
and `GETSPO` here, which puts this card into text-collection mode and eats
every command after it. See `docs/ls3-rom-commands.md`.

## What it speaks

* the five-step getter handshake with the 255 sentinel, read in Z80. BASIC
  never polls, which is what `RTC.BAS` had to do, badly, for two days
* `&E4` once at init, so a card left in `&C7` by other software is put back
  into the five-step protocol
* never `&C7`. One read per value cannot starve, but the card fills the FIFO
  with copies and the leftovers are read by the *next* getter, so values stop
  advancing — which is how the clock came to read temperature:hours:minutes
* no getter-speed commands: `get_delay_ms` in the firmware is written and
  never read. Reads drive the sequence; there is nothing to wait for

## Deliberately absent

`|EPSON`, because `&EF` is accepted but behaves exactly like DECtalk — the
Epson control language is not implemented, so an RSX for it would be a lie.
And LS3's `|CONFON`, `|CONFOFF`, `|BLOCKON`, `|BLOCKOFF` and `|SPEAKMODE`,
whose bytes mean other things here.

## |BIGCLOCK

The time in big digits, with the date and temperature under it. SPACE speaks
all three, Q quits.

The font is Michael's own, from `ZAHLEN.BAS` on `mwsoft1.dsk`:

    Zahlen fuer die Interrupt-Uhr
    (C) 1987 by Michael Wessel. MW-Soft 20.10.1987

That program POKEd 770 bytes to `&9CF0` and saved them as `zahlen.bin` for its
`DIGI-UHR.BAS` to load. 11 glyphs of 10 rows of 7 is exactly 770, so the file
was the table now in `bigfont.inc`, generated from its `DATA` statements rather
than retyped. `*` is the solid block `CHR$(143)` and `1 2 3 4` are the rounded
corners `CHR$(214) CHR$(215) CHR$(213) CHR$(212)` — all ordinary characters in
the CPC's own set, so nothing needs defining and the digits draw with TXT
OUTPUT alone. MODE 2, because eight glyphs seven wide want 80 columns.

Not TFM's `|BIGWATCH`: lifting that would be the same licence problem this
project already refuses for Amstrad's 1985 driver. This is Michael's own code,
thirty-nine years on, reading a clock it never had.

## Notes for changing it

A ROM has no writable storage of its own, so nothing here keeps state in
memory — `|BIGCLOCK`'s only state is the previous seconds, carried in `B` and
saved around every firmware call.

The jump block and the name table are **parallel lists**, and entry 0 is not a
command: it is the initialisation the ROM walk calls once per reset, and name 0
is the ROM's own name. Getting that wrong is what made the vector head ROM
start itself at every boot. The name has a space in it so it cannot be typed.

`jr` to the helpers does not reach — the ROM is larger than ±127 bytes — so
they are called with `jp`. And `OUT (C),A` uses all sixteen bits of BC, so a
byte counter cannot live there; the block transfers count in DE.

## Reset the CPC after every upload

An uploaded ROM image does **not** take effect on a running CPC. Re-uploading
`LSAI.ROM` and then typing the RSX again runs the OLD code, silently, with no
sign that anything is stale.

That cost a round of debugging on 2026-10-28: a getter fix was uploaded, tested
without a reset, reported as still broken, and chased as a second bug in the
store path. It was the same bug, in the image still running. The fix had worked.

So: upload, reset, test. The card's `n` report shows the stored image's
checksum, which tells you what is in flash -- not what the CPC is executing.
