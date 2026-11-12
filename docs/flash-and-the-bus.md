# Writing flash while being a card

Every bug worth the name on 2026-10-28 was one shape: **the card doing
something that stopped it being a card.** They presented completely
differently — a CPC crash, stuttered speech, a command that silently did
nothing, a mode report that lied — and they are all the same mistake. This
note was written so the disc emulation would not make it a fifth time, and
the disc emulation's flash discs were built to its rule.

## The rule

> While the CPC might need the card, the card may not stall.

Two things the CPC needs, continuously and without asking:

* **ROM fetches.** If a card-served ROM is mapped, the CPC fetches instructions
  from it, and its own interrupt fires every 1/300 s — whose return needs the
  upper-ROM mapping re-evaluated, which happens in `cpc_bus`'s write interrupt.
* **Audio.** The mixer is fed from the main loop and core 1 synthesises speech.

And one thing that stalls everything:

> `flash_range_erase()` parks both cores and disables interrupts for tens of
> milliseconds per 4 KB sector.

`multicore_lockout_start_blocking()` plus `save_and_disable_interrupts()` is
not a pause in one subsystem. For that window the card is not answering the
bus, not refilling audio, and not running the interrupt that tracks ROM
selection. There is no way to make an erase short enough to hide; the only
answer is not to do it then.

That is still how the ROM and drum commits below work. The flash disc library
is the exception (`firmware/flashdisc.c`). Everything the bus watcher's
interrupt reaches has been in SRAM since 2026-11-03, code and data, so its
sector writes mask only the interrupts that live in flash — through the NVIC
directly, never `irq_set_enabled()` — and leave the watcher, the ROM DMA
counter and the latch alarm running: ROM selects are applied and the disc
controller's ports answered while flash is erased underneath. Core 1 is still
parked, because DECtalk runs from flash, and the erase still waits until the
CPC has fetched nothing from the card for 20 ms.

## What that cost, concretely

| symptom | what was actually happening |
| --- | --- |
| `GHOST.BAS` died partway through its second `\|PCMUP` | `ld_store_write()` committed a sector every 512 bytes — 34 erases mid-transfer, while the CPC sat in the transfer loop fetching it from this card |
| "Erasing the sample store" came out stuttered with noise under it | 32 erases the moment the bus went quiet, which is while the sentence is still being spoken on core 1. The audio ring is 2048 samples, 93 ms: one stall is absorbed, thirty-two back to back are 640 ms of nothing, and what you hear underneath is the ring handing out what was still in it |
| `\|ROMUP` would have crashed before touching flash | `ld_rom_write()` ended with `ld_rom_select(0xFF)`, which sets `active = -1` — the card deselecting the ROM it is serving, once per 512-byte page |
| `\|PCMERASE` after any `\|PCMPLAY` did nothing | not a flash problem at all: `drum_write()` only let a hand-picked list of control bytes reach the dispatch, and `&F8` was not on it |

The first one is the instructive one, because **no counter showed it**. Zero
starved reads, zero queue drops, zero full FIFOs. Nothing was dropped. The card
simply was not there for 20 ms at a stretch, and a diagnostic that counts what
went wrong cannot see an interval in which nothing happened at all.

## How it is arranged now

**Stage in SRAM, commit when nothing needs us.** `ld_store_write()` stages into
a 64 KB window — 16 sectors, enough for the 127 pages a single `|PCMUP` can
move — and marks sectors dirty. `ld_rom_write()` writes `rom_ram[slot]`, which
*is* the image the bus reads, so an uploaded ROM is live immediately and flash
is only the durable copy. Neither touches flash.

**The main loop commits, under four conditions.** Bus quiet for 250 ms; nothing
speaking (`ls4_speak_idle()`, `greet_busy()`); 40 ms since the last sector; and
one sector per pass. An RSX between bytes is never quiet for 250 ms — `|PCMUP`
writes every 7 µs and even the paced path every 0.8 ms — so "quiet" really does
mean the CPC has gone back to BASIC. One sector at a time with gaps keeps each
stall well inside the audio ring.

**The ROM state machine keeps running through all of it.** It is fed from SRAM
by DMA, and the DMA touches no flash. That is the entire reason `rom_ram`
exists, and the old `ld_rom_write()` stopped the state machine anyway "because
answering a ROM read mid-erase is impossible", which was both wrong and the
reason it needed to.

**Confirmed on hardware, 2026-10-28.** `ROMUP.BAS` sent `TEST.ROM` from the
demo disc into slot 3; `|UPTEST` answered immediately, with no reset, which is
the SRAM image being served. (That needs the CPC to know `|UPTEST` already: it
finds RSXs through the list its ROM walk builds at boot, so slot 3 must have
held the test ROM then. On 2026-11-04, into a silent slot, the command was
unknown until `|ROMNUM` and a reset -- `ROMUP.BAS` says so now.) Then a **cold power-up** printed the test ROM's
banner during the ROM walk — and that is the only way to prove the rest of it,
because the console's slot report reads the SRAM mirror and so cannot tell a
staged upload from a committed one. The banner comes from `rom_mirror()`
reloading the slot out of flash at boot, so it says the deferred commit landed.

**What is lost:** a read between an upload and its commit sees the old flash.
`|PCMGET` straight after `|PCMUP` returns what was there before. A keypress
apart is several hundred milliseconds too late to notice, and
`ld_store_commit_pending()` is there if it ever matters.

## For the disc emulation

Changing discs costs nothing: reads do not wear flash and do not stall. Only
CPC *writes* are a problem, and they are a problem twice over — wear, and the
stall. The plan here was to buffer a whole track — nine 512-byte sectors,
4608 bytes — in RAM and write it once per track change, turning a per-sector
write storm into one commit. What was built goes further: CPC writes never
reach flash at all.

Board 1's Core2350B, the 8 MB variant (the module comes with 0, 2 or 8 MB),
carries **8 MB of PSRAM** (chip select on GP47, which the module
also links to `BOOTSEL` through `R11`; `docs/board.md`), and the disc emulation is what changed this design from
leaving it unused. The drive's disc is a working copy in PSRAM, written in
place by every SAVE, with no wear limit and no erase stall at all, and flash
is what it should be: where the image lives when the card is off. One of the
54 flash discs is copied in when it is loaded and written back only when it is
saved or swapped for another — and then only the 4 KB sectors that differ, one
or two erases after a small file rather than forty-eight, each waiting for
`quiet()` in `firmware/flashdisc.c`: speech idle, no ROM byte fetched for
20 ms, the drive's motor off (or on for over ten seconds).

## The other half of the same day

Four places answered "I am changing something" by pulling the ROM out from
under the caller, all by calling something that ends in
`ld_rom_select(ROM_NUM_NONE)`:

* LambdaDrum's channel 255, the documented way out of drum mode
* echo mode's `&FF`, the documented way out of echo mode
* the drum escape's reset
* `ld_rom_write()`, once per page of a `|ROMUP`

Leaving a mode should leave a mode. All four now stop what they are doing,
restore the speech path and return to the power-up mode, which is everything
the reset did except the one thing that broke the caller.

And two modes ate the commands meant to get you out of them: MIDI mode had no
escape at all, so `|MIDIOFF` sent `&FF &20` out of the UART and stayed put
(both now leave, the same escape serial mode uses), and drum mode discarded
every control byte not on a short list, so `|PCMERASE`, `|PCMUP`, `|PCMGET`,
the clock, `|VERSION` and `|MODE` all vanished after any `|HIT`. Every
non-zero byte without its separator now reaches the dispatch: a parameter
*always* has a `0` in front of it, so a byte without one cannot be one.
