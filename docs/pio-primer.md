# PIO, from the programs in this repository

Written for someone who has designed CPC hardware with CPLDs and
microcontrollers and wants to know what PIO actually is. It teaches from
`cpc_bus.pio` and `rom_emu.pio` rather than from toy examples, so by the end
you can read every line this project depends on.

## The one-sentence version

PIO is a handful of very small, very fast processors that do nothing but
move bits between pins and FIFOs, **one instruction per clock, always** —
which means you can count cycles and know a deadline will be met.

That last part is the whole point. It is why a CPLD can be replaced.

## Why an ATmega could not do this

LambdaSpeak 3 needs a CPLD because a Z80 write to `&FBEE` is over in about
500 ns and an ATmega cannot notice it, decide, and respond in that time —
not with an interrupt, and not with a polling loop that also has other work.
So the CPLD watches the bus, latches the byte, and raises a flag the AVR can
read whenever it gets round to it.

PIO removes the need for the CPLD because a PIO state machine *can* meet
that deadline. At 150 MHz an instruction is 6.7 ns, so 500 ns is about 75
instructions of budget — and the programs here use a handful.

## What you get

RP2040 has 8 state machines (2 blocks of 4). **RP2350 has 12** (3 blocks of
4). Each block shares a 32-instruction program memory; each state machine
has its own registers, FIFOs and pin mapping, and runs independently.

This project uses six of the twelve: on pio2 the write watcher and
`rom_select` (the fast ROM select), and on pio0 the three read responders and
the ROM responder. There are state machines to
spare but not instructions — pio0's 32 are all spoken for, 17 by the read
program and 15 by the ROM one. While the CPC is using the drive, the disc
controller borrows two of the read responders.

Per state machine:

| | |
|---|---|
| **X**, **Y** | two 32-bit scratch registers. That is *all* the storage you get |
| **ISR** | input shift register — pins shift into it |
| **OSR** | output shift register — it shifts out to pins |
| **RX FIFO** | 4 words deep, state machine → CPU or DMA |
| **TX FIFO** | 4 words deep, CPU or DMA → state machine |

Two scratch registers is the design constraint you will feel most. It shapes
`cpc_io_read` below.

## The nine instructions

That is the entire instruction set. There is no arithmetic, no memory
access, no subroutines.

| | |
|---|---|
| `IN` | shift *n* bits from pins (or a register) into ISR |
| `OUT` | shift *n* bits from OSR to pins, pindirs, or a register |
| `PUSH` | ISR → RX FIFO |
| `PULL` | TX FIFO → OSR |
| `MOV` | copy between registers, optionally inverted or bit-reversed |
| `SET` | write a small immediate to pins or a register |
| `JMP` | branch, always or on one of seven conditions |
| `WAIT` | stall until a pin, an IRQ flag, or a FIFO condition |
| `IRQ` | raise or clear a flag, to the CPU or another state machine |

`JMP` conditions: `!X`, `X--`, `!Y`, `Y--`, `X!=Y`, `PIN`, `!OSRE`. Note
what is missing — **you cannot test an arbitrary bit**. `JMP PIN` tests one
pin, chosen once in the configuration. That limitation decides real things;
see the ROM decode below.

## Pins: four independent windows

A state machine does not see "the GPIOs". It sees up to four separate,
overlapping windows, each with its own base pin and count:

| | |
|---|---|
| **IN base** | where `IN pins` starts reading |
| **OUT base** | where `OUT pins` starts writing |
| **SET base** | where `SET pins` starts writing |
| **side-set** | pins written *as a side effect* of any instruction, costing no cycle |

They may overlap and point anywhere. But each window is **contiguous** —
`IN pins, 16` reads sixteen *consecutive* GPIOs starting at the IN base.

That is why `docs/board.md` says A0–A15 must be consecutive from GP8 and
D0–D7 consecutive from GP0. It is not tidiness; it is the only way one
instruction can snapshot a whole bus.

Side-set is worth dwelling on. In `rom_emu.pio`, `mov isr, y side 1` starts
building the pointer *and* asserts ROMDIS in the same cycle. Not one after
the other — the same cycle, the first one after `jmp pin` has established
that this is an upper-ROM read, about 13 ns after /ROMEN falls. At the other
end, `set pins, 1 side 0` turns the '245 back *and* releases ROMDIS, so
ROMDIS is exactly as wide as the access. It used to be side-set on
`out pindirs`, six instructions in, and that was wrong: the machine's own ROM
was still enabled at the start of every cycle and drove the bus itself.

## Program one: catching a CPC write

```
.program cpc_io_write
.wrap_target
    wait 0 gpio 24          ; /IORQ low: an I/O cycle, and only an I/O cycle
sample:
    in pins, 32             ; D0-7 | A0-15 | /IORQ /RD /WR
    mov osr, isr            ; hold it as the newest candidate
    jmp pin, flush          ; /WR high again -> cycle over
    jmp sample
flush:
    mov isr, osr            ; the last sample taken while /WR was still low
    push noblock            ; never stall the bus if the CPU is behind
    wait 1 gpio 24          ; one push per I/O cycle, not one per sample
.wrap
```

Eight instructions. Read it line by line:

`wait 0 gpio 24` — stall until /IORQ goes low. Costs nothing while waiting;
the state machine is simply halted. It waits on /IORQ rather than /WR so
that memory writes, tens of thousands a second, never enter the program and
cannot crowd an I/O write out of a four-deep FIFO. An I/O *read* still gets
through, and the CPU drops it by its /WR bit.

`in pins, 32` — one instruction, and the *entire* bus is in ISR: data,
address and the three control lines, because the pin map was laid out so
that they are consecutive from GP0.

`mov osr, isr` — park that snapshot somewhere it will survive the next `in`.

`jmp pin, flush` — the JMP pin was configured as /WR. If /WR has gone high,
the cycle is over. Otherwise loop and sample again.

So the loop keeps overwriting OSR with an ever-newer snapshot, and when /WR
rises, OSR holds **the last sample taken while /WR was still low**. That is
deliberate: a Z80 does not drive valid data until well into the cycle, so
sampling at the start would latch garbage. This is exactly what a '374-based
card does with a latch, expressed as four instructions.

`push noblock` — hand it to the CPU. `noblock` means *discard rather than
stall* if the FIFO is full. On a bus interface that is the right choice: a
dropped byte is a bug, but a stalled state machine holds up the Z80, which
is a hang.

`wait 1 gpio 24` — sit out the rest of the I/O cycle, so that one cycle is
one push and not one per pass round the loop.

`.wrap` — jump back to `.wrap_target` with no cycle cost. It is not an
instruction; it is a hardware loop.

## Program two: answering a read, and running out of registers

The read responder has a harder job: match an address, then drive a byte
back within the cycle. Here is the shape of it:

```
.wrap_target
top:
    wait 0 gpio 25          ; /RD low
    jmp pin, top            ; /IORQ high -> memory read, none of our business
    in pins, 16             ; sample A0-A15
    mov x, isr
    mov isr, null           ; leave ISR clean for the next cycle
    jmp x!=y, top           ; not our port
    set pins, 0             ; '245 turns round to drive the CPC -- see below
    mov osr, ~null
    out pindirs, 8          ; D0-D7 become outputs
    pull noblock            ; status byte (see the underrun note below)
    mov isr, osr            ; ...and remember exactly what we are about to
                            ; serve, so the push at the end reports it.
                            ;
                            ; This costs the one instruction pio0 had left
                            ; (16 here + 15 for rom_read = 31 of 32) and it
                            ; earns it: `pull noblock` on an empty TX FIFO is
                            ; MOV OSR, X, and X holds the sampled ADDRESS. So
                            ; an underrun quietly serves &EE for &FBEE, and
                            ; &EE AND &C0 is &C0 -- an SSA-1 probe reads "no
                            ; hardware" and never writes. Until this was here
                            ; the push reported a null ISR, so a trace could
                            ; not tell a good answer from a starved one.
                            ; An underrun now shows up as fbee in the trace,
                            ; which is unmistakable.
    out pins, 8             ; put it on the bus
    wait 1 gpio 25          ; hold until /RD is released
    ...
```

Three things are worth noticing.

**The register budget is the design problem.** A read needs three values:
the address we answer to, the address we just sampled, and the byte to
reply with. There are two registers. The way out is that the status byte is
pulled from the **TX FIFO** only after the address has matched, so it never
needs a register at all. The CPU keeps the FIFO topped up -- or, while the
disc drive is busy, a DMA channel.

Nothing in the program loads Y, either: `cpc_bus_init` does it from C, with
`pio_sm_exec`, before the state machine starts. Those were once the program's
first two instructions. They moved out so the ROM responder would fit, because
pio0 holds both programs — each drives DIR, so they must share a block — and
instruction memory is the scarcer resource there.

**`pull noblock` is load-bearing.** On an empty FIFO it copies X into OSR
instead of stalling — so an underrun puts the low byte of our own port
address on the bus rather than hanging the Z80. Wrong, but bounded and
defined. Choosing a defined wrong answer over a stall is the kind of
decision PIO forces you to make explicitly.

**One state machine per port.** LambdaSpeak answers on `&FBEE`, `&FAEE` and
`&FBFE`. Matching three addresses in one state machine does not fit in two
registers — so the design uses three state machines, each with its own
expected address in Y. With twelve available, spending three is cheap. This
is the PIO way of thinking: state machines are a resource you spend to buy
simplicity, like gates in a CPLD.

## Program three: the ROM responder, and a trick worth stealing

`rom_emu.pio` must answer a memory read in the same window, but it cannot
involve a CPU at all, because both cores are busy. So the loop is
PIO → DMA → DMA → PIO.

The trick that makes it work:

```
    mov isr, y          side 1  ; ROMDIS, before anything else happens
    in x, 4                     ; the slot's 16 KB index into SRAM
    in pins, 14                 ; A0-A13 shifted in underneath them
    push noblock                ; a whole pointer -> DMA, which fetches a byte
```

`IN` shifts **left**. Seed ISR with the SRAM base shifted down by 18 (it
lives in Y), shift in the selected slot's 4-bit index from X, then the 14
address bits underneath, and what comes out is `base | slot | offset` — a
whole, valid memory pointer, built in three instructions with no
arithmetic. The DMA side then has nothing to compute: it reads that
word from the FIFO, writes it into the second channel's read-address
trigger, and the second channel fetches the byte.

That is why the ROM slots must be 16 KB-aligned. The trick only works if the
base's low 14 bits are zero.

**And a limitation worth knowing**, because it decided a part on the board.
The card must answer for the upper ROM and ignore the lower one, and the CPC
asserts /ROMEN for both. The obvious approach is to capture the address and
test A14 and A15 — but `JMP` cannot test an arbitrary bit, only the one
configured JMP pin. An earlier draft of this design therefore specified a
three-input AND gate on the board.

It turned out not to be needed, for a reason that is about the CPC rather
than about PIO: /ROMEN only goes low when A15 and A14 already agree, so
testing A15 alone is sufficient — and *that* is one pin, which is exactly
what `JMP PIN` does. One instruction, no gate.

## What PIO is bad at

Worth knowing before you reach for it:

- **No arithmetic.** No add, no compare-against-constant. `JMP X!=Y` is the
  only comparison, and it is all 32 bits.
- **Two registers.** Everything else lives in FIFOs or in the CPU.
- **32 instructions per block**, shared between the state machines in it.
- **Contiguous pins only**, which constrains the board layout.
- **No arbitrary bit tests**, as above.
- **Debugging is thin.** There is no single-step. You get a logic analyser
  and careful reading, which is why `rom_hw.c` has a CPU-loop fallback for the
  bench -- too slow for a live CPC, which it hangs, so never with the card in
  a running machine.

## The shape of a PIO design

The pattern that recurs in all three programs:

1. **PIO does what must happen on time** — watch a pin, snapshot a bus,
   drive a byte within a deadline.
2. **A FIFO decouples it** from anything slower.
3. **The CPU or DMA does what can happen late** — decode an address, decide
   what the byte means, refill the FIFO.

Which is the same division of labour LambdaSpeak 3 has between its CPLD and
its ATmega. PIO is not a different architecture; it is the same one with the
glue logic moved inside the chip and made programmable.

## Where to look next

- `sp0256/src/cpc_bus.pio` — the two bus programs, heavily commented
- `sp0256/src/rom_emu.pio` — the ROM responder and the pointer trick, and
  `rom_select`, the fast ROM select
- `sp0256/src/cpc_bus.c` — how the state machines are configured and fed
- `firmware/rom_hw.c` — the DMA chain, and the CPU fallback for bring-up
- The RP2350 datasheet, chapter 11, is genuinely readable and has the
  timing diagrams this document leaves out
