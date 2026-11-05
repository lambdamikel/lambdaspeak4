# disk/typein/

Programs meant to be **typed in at the keyboard**, not written to the demo
disc.

That is not a style preference. `FDCTEST.BAS` exists to test the card's disc
controller when `CAT` does not work -- so it cannot be loaded from a disc, and
putting it in `src/` would only mean the disc build refuses to fit it:

    disk full: 179 blocks of files, 178 available (178 KB)
      MIDIRSX.BAS   6861 bytes  7 blocks
      ...

The build globs `src/*.BAS`, and the disc has been at capacity since
2026-11-02. Anything here is deliberately outside that glob.

| | |
|---|---|
| `FDCTEST.BAS` | issues READ ID and READ DATA by hand with `OUT &FB7F` and `INP(&FB7E)`, counts the execution-phase bytes and prints the result. 35 lines. Needs a disc in the drive (`\|LOADFLASHDISC,n`, the loader's *Flash discs* tab, or `tools/dskloader.py`); `GO` is on by default, so pressing it turns the controller's reads off. See [`docs/disc-emulation.md`](../../docs/disc-emulation.md). |
