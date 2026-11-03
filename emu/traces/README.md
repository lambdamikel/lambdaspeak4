# Captured controller traces

What AMSDOS and Parados actually got out of MAME's uPD765, one line per
access to `&FB7F`:

    W 66 80     the CPU wrote 66 while the Main Status Register read 80
    R 40 D0     the CPU read 40 while it read D0
    M 01 00     a write to the motor port at &FA7E

The MSR is recorded beside every byte, which is what lets its `EXM` bit
separate command and result bytes from the 512-byte sector payloads.

| | |
|---|---|
| `amsdos-cat-run.txt` | `CAT` then `RUN"HELLO`, cpc6128, AMSDOS |
| `amsdos-save.txt` | `CAT`, a BASIC line, then `SAVE"ZZ`, cpc6128, AMSDOS |
| `parados-save.txt` | the same, cpc464 + DDI-1 with PARADOS V1.1 at ROM 7 |

All three were taken against `disk/lambdaspeak-ai.dsk`, and all three replay
against a **pristine** copy of it -- including the two that write, because
the emulation performs the same writes in the same order as the real
controller did. That is why no extra fixture is committed.

Recapture with `emu/fdctrace.lua`; replay with `sp0256/host/upd765_test`.

## The PlayCity trace

`reset10.txt.xz` is a different kind of recording: **what real PlayCity
software puts on the bus.** ReSeT #10 is the PT3 TurboSound music disc by the
card's own author, played on `cpc6128 -exp playcity` under MAME, with every
I/O access to `&F8xx`/`&F9xx` tapped — 78,686 writes and, significantly, zero
reads. Lines are `seconds address byte`:

    22.900416000 F880 77
    22.900420000 F880 04
    22.902981000 F988 00

It is here because it is the only test material in the tree that we did not
write ourselves, and it earned its place immediately: the `$77` on the first
line is a CTC control word the decode used to ignore, which would have played
the whole disc an octave out. Replay it through the emulation with

    xz -dc emu/traces/reset10.txt.xz | sp0256/host/pcreplay - ours.wav 48000

and recapture with `DSK=ReSeT10.dsk tools/run_reset10.sh`, which also writes
MAME's own rendering beside it for comparison. `docs/playcity.md` has the
measurements. The disc itself is in `Playcity_examples.zip` on CPCWiki and is
not redistributed here.
