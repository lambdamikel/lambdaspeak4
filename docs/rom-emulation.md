# Expansion-ROM emulation

The card serves expansion ROMs itself, from eight 16 KB slots, so it brings
its own command set rather than needing a ROM board beside it. That command
set is the card's own ROM, LambdaSpeak AI: `rom/lsairom.asm`, with the built
image committed as `roms/LSAI.ROM` and every RSX in
[rsx-commands.md](rsx-commands.md).

**Third-party images are not in this repository** -- TFM's LambdaSpeak III
ROM, `LS3.ROM`, among them. They are uploaded, over the protocol (`&F6`,
which `|ROMUP` sends) or over USB with `tools/romloader.py`, and kept in
flash, which also means any slot can be swapped without rebuilding anything.

## One chip, not two

The original plan was a second Pico for this. It turned out not to be needed,
for a reason that only became clear once the bus interface existed: the main
chip already has **A0–A15 and D0–D7 wired** for `cpc_bus`. ROM emulation
therefore costs two more pins — a strobe in and ROMDIS out — rather than a
whole second chip, its own bus buffers and the board area for both.

What the job does need is an answer inside a Z80 memory cycle. The CPC's
gate array releases WAIT one cycle in four, so every memory machine cycle is
stretched to four T-states -- 1 us at 4 MHz -- which leaves roughly **500 ns**
from /ROMEN to data required. More generous than a bare Z80, and still far
outside what a CPU running DECtalk could promise. No core here has that slack: core 0 runs the bus poll and the audio
mixer, core 1 runs DECtalk. So the response path never touches a core:

```
/ROMEN ──► PIO ──► DMA ──► DMA ──► PIO ──► D0-D7
           addr    ptr     byte    drive
```

PIO captures the address and, because IN shifts left, builds a **complete
pointer** by shifting those 14 bits in underneath a preloaded base — so the
DMA side is pure plumbing and never has to add anything. The first channel
writes that pointer into the second channel's read-address trigger, which
both aims it and starts it; the second fetches one byte into the PIO's TX
FIFO. The first uses RP2350's `TRIGGER_SELF` transfer mode to re-arm after
each single transfer, which is what that mode was added for. The second must
not: the first triggers it, and its count of 1 is reloaded on every trigger.
Giving both `TRIGGER_SELF` made the second send the same byte over and over
until the FIFO filled, and was why the first board served exactly one byte
(`firmware/rom_hw.c` has the story).

The slot base must be 16 KB-aligned for the pointer trick to work. It is, and
it is not in flash: at start-up the eight images are mirrored into 128 KB of
SRAM, each slot 16 KB-aligned, and the bus is served from there. DECtalk runs
from flash too, so a ROM read that missed the XIP cache would add a QSPI line
fill of several hundred nanoseconds to a path that already costs about 220.

## No gate

An earlier draft put a small logic gate on the board, to make
`/ROMEN AND A14 AND A15`. There is none. The CPC asserts `/ROMEN` for
**lower**-ROM reads as well, and this card answers only for the upper ROM --
but the gate array drives `/ROMEN` low only when A15 and A14 already agree,
both 0 for the lower ROM and both 1 for the upper. So A15 alone says which ROM
is being read, and that is one pin: the PIO waits for `/ROMEN` and tests A15
with a single `jmp pin` (`rom_emu.pio`). The address is valid well before
`/ROMEN` falls, so A15 is stable when it is tested.

Everything else is already gated: which ROM *number* answers is a slower
question, settled by writes to the select register, so it is handled either
by the bus interrupt starting and stopping the state machine or, with `QS`
on, by PIO and DMA setting its `X` (*Selecting a ROM*, below).

## Where the ROM number comes from

**Not from the ROM.** An expansion ROM's first four bytes are its prefix --
type, mark number, version, modification level -- followed at byte 4 by a
pointer to its RSX command table. The *type* byte says what kind of ROM it
is: 0 foreground, 1 background (which is what an RSX ROM like TFM's is), 2
extension. There is no slot number anywhere in it.

The number is a property of the **hardware**. On a conventional ROM board it
is a jumper or a switch; here it is `&D0`, which tells a slot which number
to answer to. The same image works at any number.

**And it must persist, which is the part that is easy to get wrong.** The
CPC looks for expansion ROMs exactly once, during the ROM walk in its boot
sequence: it selects each number in turn, reads the prefix at `&C000`, and
initialises whatever answers. Nothing rescans afterwards.

So an assignment made while the machine is running does nothing until the
CPC is reset -- and if it did not survive a power cycle, the ROM would never
be found at all, because by the time anything could assign a number the walk
is long over. The map therefore lives in its own flash sector below the
images, is loaded at start-up, and is **not** cleared by a protocol reset.
Set the number once; from then on the ROM is simply there.

Numbers 1-15 are the usual range. Avoid 0, which is BASIC. 7 is for the disc ROM:
on a 464 the card's own AMSDOS or Parados goes there, and the 664/6128 build
never answers 7.

## Off until told otherwise

**A card out of the box answers to no ROM number at all**, and this is
deliberate rather than incidental. Plenty of CPCs already have a ROM board
fitted, and two cards answering the same number would put two drivers on the
data bus and on ROMDIS at the same instant. The card cannot detect that --
it has no way to see whether something else answered -- so it must not
guess.

Three things enforce it:

* The flash map starts with no valid magic, so nothing is loaded.
* `ROM_NUM_NONE` is 255, which is also what erased flash reads as, so a
  blank sector means "answer to nothing" even if the magic check were
  bypassed.
* `rom_number[]` is **initialised to 255 in its declaration**, not left to
  zero-initialise. A static array of zeros would mean every slot claiming
  ROM 0 -- BASIC -- which is the worst number it could pick. `proto_test`
  walks all sixteen numbers on a fresh card and checks that none is claimed.

Turning it on is one command and it sticks: `&D0`, slot, number. Turning it
off again is the same command with 255.

## Selecting a ROM

The CPC writes the ROM number to `&DFxx` — decoded on **A13 being low**, not
on the whole address, which is how the machine itself decodes it. The number
goes to every expansion at once and each answers only for its own, so an
unmatched number is not an error: it means another card is being addressed
and this one must go quiet. When no slot matches, the state machine is
stopped -- or, with the fast select below, kept running with `X` at 0, which
its gate reads as "not ours" -- and that is the only thing keeping this card
off the data bus and off ROMDIS while another card's ROM is read.

**Two ways to apply a select, and `QS` picks one** (remembered in flash):

* **The bus interrupt** -- what there was until 2026-11-17, and still the
  default on fresh flash. The write watcher's interrupt sees the `OUT`,
  stops the state machine, puts its pins back, sets it to the new slot and
  starts it: 1-3 us once the interrupt has the word, plus the PIO push and
  the entry before it. The CPC firmware reads the new ROM well after that.
  FutureOS does not -- its cross-ROM stubs jump into the new ROM 1.5-2 us
  after the `OUT` ([`futureos.md`](futureos.md), gotcha 1).
* **The fast select** -- no CPU at all. `rom_select`, a state machine on pio2
  beside the write watcher, sees the `OUT` and pushes a pointer into a
  256-entry table; two DMA channels write the table's entry -- one encoded
  `set x, n` -- into the ROM responder's instruction register. About 0.15 us
  after `/WR` rises, against the ~0.25 us before the Z80's next fetch can
  begin. The ROM responder is never stopped: it builds its pointer from `Y`
  (SRAM's base, constant) and `X` (the slot's 16 KB index, or 0 for "not
  ours", which a `jmp !x` in front of the ROMDIS side-set turns into
  silence). The instructions that cost came out of RP2350's `mov pindirs`,
  so pio0 stayed at 31 of 32 (the status capture in `cpc_io_read` has since
  taken the last one: it is full, 32 of 32).

Both keep the same books -- `active`, the counters, `n` -- and `n` says which
one is applying selects. The table is rebuilt whenever a ROM number changes.

| | |
|---|---|
| `&F6` | upload: slot, then 16384 bytes |
| `&D0` | assign: slot, CPC ROM number (255 = never answer) |
| — | there is no enable byte: `&D0 slot 255` is the off switch |

`&F6` and `&D0` are two of the five control bytes LambdaSpeak 3 left
unassigned. `&C0` and `&C1` went to LambdaDrum, and `&C4` to LambdaSpeak
FS's echo-byte mode -- an earlier draft spent it on a ROM enable, which was
both a collision and redundant, since a slot with no number assigned already
answers to nothing.

Eight slots live in flash just below the sample store, so both survive a power
cycle. The ROMs cost RAM all the same: the bus reads the 128 KB SRAM mirror,
and flash is the durable copy. A protocol reset (`&FF`) clears neither the
images nor the ROM *number* assignments — a reset should not cost a 16 KB
upload, and the map is configuration the CPC can only act on during its boot
ROM walk. Nor does it touch which ROM is selected: that is the CPC's state,
written to `&DFxx`, and a peripheral reset on a real ROM board leaves it alone.

## How it was proven

The slot logic, the select decode and the upload are checked by
`sp0256/host/proto_test`.

The DMA chain could not be, without hardware -- it was the one part of this
project that needed a logic analyser rather than reasoning. It is proven on
the hardware now: the cards have served ROMs to a CPC 464 since October 2026,
LSAI, TFM's LS3.ROM and the disc ROMs among them -- the rev 2 prototype
through the full regression pass of 2026-11-04 and to a 6128 on 2026-11-06,
and the first rev 3 card through its regression pass and CPC Lisp's six ROMs
on 2026-11-27. The bring-up path it was brought up with is still there:

```sh
cmake -S firmware -B firmware/build -DDECTALKMINI_PATH=/path/to/DECtalkMini \
      -DROM_HW_CPU_LOOP=ON
```

which answers from the CPU instead — the same protocol, plainly correct,
certainly too slow at full CPC speed, but enough to prove the wiring and the
image before trusting the DMA. Pass it as an option, never
through `CMAKE_C_FLAGS`, which replaces the SDK's flags rather than adding to
them and quietly drops `-mcpu=cortex-m33`.

## The ROM loader GUI: reworked, not patched

**Done.** `tools/romloader.py` is the result: eight slots, one pulldown each,
each coming up showing what the card says is in it, and changing a pulldown is
the whole upload -- no file, slot and number to choose separately.
[`console.md`](console.md), *The loader: ROMs, flash discs and drum kits*,
describes it. What follows is the
report that started it, kept for the reasoning.

Reported by Mike, 2026-10-21, after using `tools/romloader.py` on the bench
through an evening of ROM swapping:

> please record that your ROM loader has various usability bugs, too... it
> should be as simple as possible. chosing a file and asigning it to a slot
> doesn't seem to work reliably, etc.

Recorded as observed, without a diagnosis, because none had been made then. The
one bug found and fixed so far was adjacent to this and is worth remembering as
a clue rather than as the answer: the slot's ROM-number field defaulted to 6
regardless of what the slot already answered to, so loading a replacement image
into slot 0 silently moved it from ROM 1 to ROM 6 and the CPC stopped seeing
it. It now follows the slot's current number. That the trouble persists after
that fix suggests the file-to-slot binding is wrong somewhere else too, not
that the fix was incomplete.

**The design note matters more than the bug list.** "As simple as possible" is
a direct instruction and the GUI of the time did not meet it: it asked for a file,
a slot and a ROM number as three independent choices, which means three ways to
get it wrong and no feedback until the CPC fails to list the ROM. What is
actually wanted is picking a file and having the obvious thing happen.

What was worth doing, as it was written down then:

- **Drive it from the card, not from the form.** Read the live slot table over
  USB first (`n` already prints slots, numbers, headers and the select log) and
  show the eight slots as they actually are, so the GUI reflects the card rather
  than a set of defaults.
- **Make the ROM number follow the slot** unless deliberately changed, and show
  what the CPC will see.
- **Verify after writing** by reading the slot table back, and say so plainly.
  A silent success that did not happen is the worst of the failure modes here.
- **Test the whole path on hardware**, not just the upload: the one fixed bug
  was invisible to anything short of asking the CPC to list its ROMs.

The console path still works without the GUI: `ROM`, then a slot byte, a
ROM-number byte, and 16384 bytes, with `n` to confirm.
