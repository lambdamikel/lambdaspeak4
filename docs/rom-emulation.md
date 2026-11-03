# Expansion-ROM emulation

The card carries TFM's LambdaSpeak III RSX ROM itself, so it brings its own
command set rather than needing a ROM board beside it.

**The ROM image is not in this repository.** It is third-party, and it is
uploaded into flash over the protocol (`&F6`), which also means it can be
swapped without rebuilding anything.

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
ROMRD ──► PIO ──► DMA ──► DMA ──► PIO ──► D0-D7
          addr    ptr     byte    drive
```

PIO captures the address and, because IN shifts left, builds a **complete
pointer** by shifting those 14 bits in underneath a preloaded base — so the
DMA side is pure plumbing and never has to add anything. The first channel
writes that pointer into the second channel's read-address trigger, which
both aims it and starts it; the second fetches one byte into the PIO's TX
FIFO. Both use RP2350's `TRIGGER_SELF` transfer mode to re-arm after each
single transfer, which is what that mode was added for.

The slot base must be 16 KB-aligned for the pointer trick to work. It is:
slots are 16 KB and sit at a 64 KB boundary in flash.

## The one gate

`ROMRD` is `/ROMEN AND A14 AND A15`, made by a small logic gate on the board.

It has to be done in hardware. The CPC asserts `/ROMEN` for **lower**-ROM
reads as well, and this card answers only for the upper ROM, so the three
conditions have to be true at the same instant. PIO can wait on one pin level
but cannot test a conjunction of three, and doing it in the CPU would spend
the entire timing budget. Conventional CPC ROM boards decode it the same way.

Everything else is already gated: which ROM *number* answers is a slower
question, settled by writes to the select register, so it is handled in
software by starting and stopping the state machine.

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

Numbers 1-15 are the usual range. Avoid 0, which is BASIC, and 7 on a
machine with a disc drive, which is AMSDOS.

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
stopped, which is the only thing keeping this card off the data bus and off
ROMDIS while another card's ROM is read.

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
cycle and neither costs any RAM. A protocol reset clears the ROM *number*
assignments but deliberately leaves the images alone — a reset should not
cost a 16 KB upload.

## What is unproven

The slot logic, the select decode and the upload are checked by
`sp0256/host/proto_test`.

The DMA chain is not, and cannot be without hardware. It is the one part of
this project that needs a logic analyser rather than reasoning. So there is a
bring-up path:

```sh
cmake -S . -B build -DROM_HW_CPU_LOOP=ON ...
```

which answers from the CPU instead — the same protocol, plainly correct,
certainly too slow at full CPC speed, but enough to prove the gate, the
wiring and the image before trusting the DMA. Pass it as an option, never
through `CMAKE_C_FLAGS`, which replaces the SDK's flags rather than adding to
them and quietly drops `-mcpu=cortex-m33`.

## The ROM loader GUI needs reworking, not patching

Reported by Mike, 2026-10-21, after using `tools/romloader.py` on the bench
through an evening of ROM swapping:

> please record that your ROM loader has various usability bugs, too... it
> should be as simple as possible. chosing a file and asigning it to a slot
> doesn't seem to work reliably, etc.

Recorded as observed, without a diagnosis, because none has been made yet. The
one bug found and fixed so far was adjacent to this and is worth remembering as
a clue rather than as the answer: the slot's ROM-number field defaulted to 6
regardless of what the slot already answered to, so loading a replacement image
into slot 0 silently moved it from ROM 1 to ROM 6 and the CPC stopped seeing
it. It now follows the slot's current number. That the trouble persists after
that fix suggests the file-to-slot binding is wrong somewhere else too, not
that the fix was incomplete.

**The design note matters more than the bug list.** "As simple as possible" is
a direct instruction and the current GUI does not meet it: it asks for a file,
a slot and a ROM number as three independent choices, which means three ways to
get it wrong and no feedback until the CPC fails to list the ROM. What is
actually wanted is picking a file and having the obvious thing happen.

Worth doing when this is next opened:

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

Until this is reworked the console path is the reliable one: `R`, then a slot
byte, a ROM-number byte, and 16384 bytes, with `n` to confirm.
