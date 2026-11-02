# Disc emulation

The working document. The feasibility study is in
[`board.md`](board.md#disk-emulation-how-feasible) — why it is tractable, the
two tiers, the prior art and the risks. This is what has been *measured*, and
it is the specification the controller gets written against.

**Tier 2 was chosen** on 2026-11-02: real uPD765 emulation, with the user's own
AMSDOS or Parados in a ROM slot. Tier 1 — our own disc ROM talking a private
protocol — was rejected because the M4 card already reaches disc images that
way by patching the firmware, so building it again adds nothing. What neither
route gives you is **software that drives the controller directly** instead of
going through AMSDOS, and that is the whole point of emulating one.

## What is already in place

| | |
|---|---|
| somewhere to put the image | 8 MB of PSRAM, measured on board 1 |
| somewhere to put the disc ROM | eight 16 KB slots, uploadable over USB |
| room for the port matcher | `pio1` entirely free — 4 state machines, 32 instructions |
| reading the container | `sp0256/src/dsk.c`, tested on 107 real images |

## The decode, measured

Taken in MAME on a `cpc6128` by tapping the whole of `&F000`–`&FFFF` and
recording every I/O address AMSDOS touches during a `CAT`. The method matters
because the documentation and MAME disagree about `A7`, and the card has to
match the machine.

| address | what | accesses | A10 | A8 | A7 | A0 |
|---|---|---:|:---:|:---:|:---:|:---:|
| `&FB7E` read | Main Status Register | 63,851 | 0 | 1 | **0** | 0 |
| `&FB7F` read/write | data register | 2,085 | 0 | 1 | **0** | 1 |
| `&FA7E` write | motor control | 4 | 0 | 0 | 0 | 0 |
| `&F8FF` write | peripheral reset | 1 | 0 | 0 | 1 | 1 |

**`A7` is 0**; MAME is right and the reference documentation is not. So the
matcher is `A10 = 0`, with `A8` choosing controller from motor and `A0`
choosing the data register from the status register.

**Thirty status reads for every data read**, in one directory listing. The
Main Status Register is the hot path by a wide margin, it is one byte, and
serving it is the same shape as the ROM responder that already works.

Motor control takes `01` to start and `00` to stop — four writes for a `CAT`.

## The command set, measured

Captured by tapping `&FB7F` with the MSR alongside each access, so the
`EXM` bit separates command and result bytes from the 512-byte payloads.
Traced over a `CAT`, a `RUN"` and a `SAVE"`.

**Seven commands. That is all AMSDOS uses** — the study guessed nine.

| opcode | command | parameters | result |
|---|---|---|---|
| `03` | SPECIFY | `A1 03` | none |
| `07` | RECALIBRATE | `00` | none, then SENSE INT |
| `0F` | SEEK | `00 cyl` | none, then SENSE INT |
| `08` | SENSE INTERRUPT STATUS | none | `20 00` |
| `4A` | READ ID (MFM) | `00` | `00 00 00` + C H R N |
| `66` | READ DATA (MFM, SK) | 8 bytes | `40 80 00` + C H R N |
| `45` | WRITE DATA (MFM) | 8 bytes | `40 80 00` + C H R N |

The opcodes carry their modifier bits: `0A | MFM`, `06 | MFM | SK`,
`05 | MFM`. Mask with `0x1F` to dispatch.

READ and WRITE DATA take `HD/US, C, H, R, N, EOT, GPL, DTL`, for example
`00 00 00 C1 02 C1 2A FF` — drive 0 head 0, cylinder 0, head 0, record `C1`,
size code 2 (512 bytes), EOT `C1`, gap 3 `2A`, DTL `FF`.

### The one that would have cost a day

**Every READ DATA and WRITE DATA returns `ST0 = 40`, `ST1 = 80`.** All
eighteen reads and all four writes in the trace, without exception.

`ST0` bit 6 is abnormal termination and `ST1` bit 7 is End of Cylinder. That
looks like an error and is not: AMSDOS sets `EOT` equal to `R` so that exactly
one sector is transferred, and a controller that reaches `EOT` terminates with
End of Cylinder by definition. **It is the normal case and AMSDOS expects it.**

An implementation written from the datasheet would return `ST0 = 00` for a
successful read — a status AMSDOS never sees from real hardware. Returning the
"correct" answer would be the bug.

READ ID, by contrast, does terminate normally: `ST0 = 00`, `ST1 = 00`.

### Parados agrees, exactly

Measured 2026-11-02 the same way, on a `cpc464` with a DDI-1 and
**PARADOS V1.1 (1997, Quantum Solutions)** in the ROM box at number 7, where
it displaces the DDI-1's AMSDOS and announces itself at boot. This matters
because Parados is what Michael runs, and a specification taken from AMSDOS
alone would have been an assumption about it.

It is not an assumption. Parados issues **the same seven commands, with the
same opcodes, the same parameters and the same result bytes** — including
`ST0 = 40`, `ST1 = 80` on every one of its eighteen reads and four writes.

The only two differences are cosmetic: it sends SPECIFY twice rather than
once, and its first READ ID on track 0 reports `C3` where AMSDOS reported
`C8` — rotational position at the moment of asking, not a difference in
behaviour.

So the controller can be built to one specification and both disc ROMs are
satisfied.

### A sequence, as it actually runs

    W 03  A1 03              SPECIFY
    W 07  00                 RECALIBRATE drive 0
    W 08                     SENSE INT      -> 20 00   (seek end, cylinder 0)
    W 4A  00                 READ ID        -> 00 00 00  00 00 C8 02
    W 66  00 00 00 C1 02 C1 2A FF           READ DATA
          <512 bytes through &FB7F, EXM set>
                             result         -> 40 80 00  00 00 C1 02

The first sector READ ID reports on track 0 is `C8`, not `C1` — the ids are
reported in the order they pass the head, which is why `dsk.c` does not sort
them.

## Still to measure

* **FORMAT TRACK**, which nothing above exercised. A `|FORMAT` or a disc
  utility would catch it.
* **What happens on error** — a missing sector, a wrong id. Worth capturing
  deliberately, because the status bytes are the whole interface and the happy
  path has just shown that the obvious answer can be the wrong one.
