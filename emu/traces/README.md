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
