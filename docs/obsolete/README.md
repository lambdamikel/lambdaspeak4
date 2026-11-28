# Obsolete: rev 1 and rev 2

**Build rev 3.** Everything in this folder is history: the earlier
revisions of the board and what building them taught. None of it is needed
to build or use a card. The board to build is described in
[`../board.md`](../board.md) and built with
[`../bring-up.md`](../bring-up.md); its gerbers are in
[`../../hardware/`](../../hardware/).

| rev | git tag | what happened to it |
|---|---|---|
| 1 | `rev1-fabricated` | ordered from JLCPCB on 2026-10-02, **never built**. No revision marking on the silkscreen |
| 2 | `rev2` | **board 1**, the prototype. A better route than rev 1, `REV 2` on the silkscreen. It ran in a CPC 464 from 2026-10-16, and all the firmware up to rev 3 was developed on it |
| 3 | `rev3` | the current board: rev 2 plus `D6`, `R37` and `C18`, re-routed, `REV 3` on the silkscreen. The first card was built on 2026-11-27 |

What rev 2 lacks, and why rev 3 has it:

* **`D6`, a Schottky on `ROMDIS`.** On rev 2, `U5` drives `ROMDIS` push-pull
  and holds the shared line low, so no other ROM board can assert it. A
  DDI-3's Parados ROM vanished because of it. Board 1 got the diode as a bodge
  across a cut trace.
* **`R37`, a pull-up on `U1`'s `DIR`.** Without it the data bus buffer faces
  the CPC until the firmware has started.
* **`C18`, a reservoir capacitor at the MP3 module's header.**

To look at a board as it was made, check out its tag. `main` only carries
rev 3.

| file | |
|---|---|
| [`board-1.md`](board-1.md) | board 1: the `ROMDIS` fault and its bodge, what rev 3 took from it, and the full bring-up log of October 2026 |
| [`rev2.md`](rev2.md) | the notes kept while rev 2 was built and rev 3 designed: each change, the copper and silkscreen details, what was verified on board 1 |
