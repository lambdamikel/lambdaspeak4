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

What the job does need is an answer inside a Z80 memory cycle, roughly 250 ns
at 4 MHz. No core here has that slack: core 0 runs the bus poll and the audio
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
| `&C4` | enable or disable the emulation |

These are the last three control bytes LambdaSpeak 3 left unassigned; of the
whole range only `&F6`, `&D0`, `&C4`, `&C1` and `&C0` were free, and the
other two went to LambdaDrum.

Four slots live in flash just below the sample store, so both survive a power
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
