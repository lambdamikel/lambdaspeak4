# Rev 3 bring-up

Rev 3 is board 1's circuit -- a rev 2 PCB that has run everything since
2026-10-16 -- plus three parts, `D6`, `R37` and `C18` ([`rev2.md`](rev2.md)).
Nothing moved to another GPIO, so **the firmware builds are the same** --
the 464 one, and `-DCPC_664_6128=ON` for a 664/6128 -- and
most of this is board 1's [bring-up order](board.md#bring-up-order) again.
What is new is checking the three parts. Each one has a step below where it
shows, and the step says what rev 2 did there instead, so a wrong reading
means something.

Rev 3 needs its own Core2350B, since board 1's is soldered in. Mike's spares
carry the same flash and 8 MB PSRAM as board 1's ([`board.md`](board.md),
*Pin assignment*: *Board 1 has the 8 MB variant*).

## 0. The module, before it is soldered

Board 1's step 0: `SW4` held, `SW1` pressed and released, then the package
bit and the flash size. An RP2350**B** with 16 MB, or nothing goes further.

## 1. Before any power: a meter

| check | expect | why |
|---|---|---|
| `VBUS`, `VCC`, `+3V3` each to `GND` | no short (not under ~100 Ω) | the new route |
| `D6` in diode mode: red on `U5` pin 3, black on `J1` pin 43 | ~0.2 V forward, open the other way | `D6` lets `U5` pull `ROMDIS` high and never low. The band (cathode) is on the square pad marked `K`, the `J1` side |
| `C18`'s stripe | on the **round** pad, the `GND` side; `+` on the square pad, `VBUS` | an electrolytic fitted backwards on a 5 V rail is the one part here that fails loudly |
| `R37`: `U1` pin 1 to `U1` pin 20 | about 10 kΩ | the `DIR` pull-up |

## 2. USB power, blank module: `DIR` should already be high

With nothing flashed, the RP2350 stays in its boot ROM and never touches
`GP27`; its pad sits with the chip's own weak pull-down on. That is the
window `R37` is for.

* `+3V3` at `U1` pin 20: 3.3 V.
* **`U1` pin 1 (`DIR`): well above 2 V**, about 2.7 V or more -- `R37`'s
  10 kΩ against a pad pull-down of tens of kΩ. On rev 2 this reads **0 V**:
  the '245s point at the CPC until the firmware runs, which is the
  contention `R37` removes. A low reading here means `R37` is missing or
  open.

## 3. Firmware

The same UF2 as board 1, copied to the `RP2350` drive with `SW4` held at
reset ([`../README.md`](../README.md), *Building and flashing*). On the
console:

* `h`, the self-test -- **wait about 10 s after boot first**: during the
  boot greeting the Emu modes are busy and `h` refuses rather than fail.
* The greeting itself is the first audio check.

## 4. Filling the card

A new module has empty flash: no ROM slots, no drum kit, no flash discs.
Board 1's are worth copying rather than rebuilding -- the flash discs with
their labels, the ROMs, the DR-660 kit. With both cards on USB, the ROMs and the
kit go in through `tools/romloader.py` as before; for the discs, a short
card-to-card copy over `dskloader.py`'s `--get` / `--slot` is the job (to be
written when the board is here). The **CPC stays off** while anything is
written to the card.

## 5. In the CPC 464

Board 1's place, the same expansion chain.

* BASIC comes up with `LambdaSpeak AI ROM 1.0` in the boot messages, and
  `|LSAIHELP` prints its commands: the ROM emulation, and the card's own
  drive of `ROMDIS`, now through `D6`. That drive arrives at
  the CPC about 0.25 V lower than on board 1's straight track -- ~3.05 V
  against the 2.0 V the CPC needs, so nothing should notice.
* **`ROMDIS` shared -- the test board 1 failed before its bodge.** A second ROM
  board alongside the card: the DDI-3 running Parados, as on 2026-10-16.
  Both must work -- Parados's prompt *and* the card's RSXs. Without `D6`,
  `U5` held `ROMDIS` low and Parados vanished; board 1 passes only because
  of its bodge.
* **`C18`, by ear.** Play from the MP3 module (`J4`) through the CPC and the
  line out and listen for ticking or whine that follows SD card activity --
  [`rev2.md`](rev2.md), *Bulk decoupling at J4*. Board 1 has no `C18`, so
  it is the comparison.

## 6. The regression pass

[`evening-tests.md`](evening-tests.md), every round, as board 1 passed it on
2026-11-04 and 2026-11-05, and on a 6128 with the 664/6128 build if one is to
hand (board 1 passed that on 2026-11-06). Then rev 3 replaces board 1, and the rev 1 and
rev 2 material in these docs goes.
