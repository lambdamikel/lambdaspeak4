# Board 1: the rev 2 prototype

**Obsolete.** This is the history of the board the firmware was developed on.
The board to build is **rev 3**: [`../board.md`](../board.md) describes it and
[`../bring-up.md`](../bring-up.md) builds it. Nothing here is needed to build
or use a rev 3 card.

Board 1 was a **rev 2** PCB. It ran in a CPC 464 from 2026-10-16, and every
line of firmware up to rev 3 was written on it. Rev 3 is rev 2 plus three
parts, and board 1 is why:

* **`D6`**, a Schottky on `ROMDIS`. Without it the card holds the shared
  line low and no other ROM board can assert it. Board 1 lost a DDI-3's
  Parados ROM this way, and was bodged (below).
* **`R37`**, a 10 kΩ pull-up on `U1`'s `DIR`, so the data bus buffer faces
  the card, not the CPC, before the firmware has started.
* **`C18`**, 100 µF at the MP3 module's header ([`rev2.md`](rev2.md), *Bulk
  decoupling at J4*).

Rev 1 was ordered on 2026-10-02 and never built. The artwork of each
revision is tagged in git: `rev1-fabricated`, `rev2` and `rev3`. To see a
board as it was made, check out its tag, not `main`.

[`rev2.md`](rev2.md) is the running list of what changed from rev 1 to rev 2
and from rev 2 to rev 3, with what board 1 taught.

## The `ROMDIS` fault, and the bodge that fixed it

From `board.md`'s *ROMDIS* section as it stood on board 1. On rev 3 the
diode is `D6`, on the board.

The first draft noted that a second ROM card sharing the machine could fight
a push-pull driver, and that driving ROMDIS through something that only ever
pulls high would or-together instead -- but did not design it in, because
stacking two ROM cards seemed unusual and it cost a part. Rev 3 does: `D6`,
below.

### It happened, on 2026-10-16

**A DDI-3 with Parados is that second ROM card.** With this card plugged
into the same machine its ROM vanished entirely: the 464 booted to BASIC
with cassette only and no Parados banner, and pulling this card out brought
it straight back.

`U5` is push-pull. It does not release `ROMDIS`, it holds it **low**
continuously for as long as the card is powered, so the DDI-3 could never
assert it and its ROM was never enabled. `R3` cannot help -- a 2k2 pull-down
loses to a totem-pole output every time.

It cost most of an evening because every plausible software cause had to be
eliminated first, and each elimination was clean and each was wrong:

* `ROMDIS` measured 0 V at `U5` pin 3, which looked like the card keeping
  out of the way. It was the card **holding the line down**. The same
  reading means both things and nothing distinguishes them from one side.
* `rom_hw_init` makes GP29 a PIO output before the state machine runs, which
  looked like the obvious suspect. Compiling the ROM emulation out entirely
  (`-DNO_ROM_EMU=ON`) changed nothing.
* The RP2350 brings its pads up with the pull-down on, so `U1`'s DIR is low
  until `cpc_bus_init` runs, and the CPC scans its ROMs during exactly that
  window. Resetting the CPC alone, with the card long since booted, changed
  nothing.
* Flashing `firmware/smoke/`, which drives GP27 high and touches no other
  bus pin and runs no PIO at all, changed nothing. That is what proved it
  was not firmware: the card was inert and the ROM was still gone.

**The fix is one diode.** Cut the track at `U5` pin 3 and bridge the cut
with a Schottky, **anode on `U5`, cathode toward `ROMDIS`**. `U5` can then
pull the line high and never low, `R3` provides the idle state, and the two
cards or-together as this section always said they should. A 1N5817 drops
about 0.25 V at the 1.4 mA `R3` draws, leaving ~3.05 V against the CPC's
2.0 V V_IH.

Cutting the track alone, with no diode, is a complete fix for any machine
where this card does not need to supply a ROM -- which is every machine
until step 7 works. (Step 7 passed on 2026-10-18, and the diode below is what
lets the card supply ROMs and share the line.)

**Done on the first board, and Parados came straight back.** `J1` pin 43 is
a plated through-hole, so both layers meet at the pin: the front trace runs
on to `R3`, the back trace went to `U5`. Cutting the **back** trace alone
disconnects `U5` and leaves `R3` tied to the pin, which is the whole fix.

Two checks afterwards, board unpowered: `U5` pin 3 to `J1` pin 43 reads
**open**, and `J1` pin 43 to ground reads **2k2** -- the second one being
what proves ROMDIS is still held low at the connector rather than floating.

Worth knowing for anyone doing it: `ROMDIS` has exactly one via, beside
`U5` pin 3. The via near `U3` is `GP29`, `U5`'s **input**, and cutting that
instead would leave the input floating -- a 74LVC input that settles high
would drive ROMDIS high and disable every ROM in the machine, internal one
included. Strictly worse than the fault being fixed.

**The diode is in, and it works.** Fitted on the first board the same
evening, bridging the cut: a 1N5817 with its anode on the `U5` side and the
band toward `J1` pin 43. Parados still announces itself on boot, which is
the test that matters -- it proves the diode blocks while `U5` idles, so
the DDI-3 can assert `ROMDIS` freely. And our own responder can now assert
it too, which the bare cut did not allow.

Use a **Schottky**, not a signal diode. The drop comes straight off the
asserted level: a 1N5817 leaves about 3.05 V against the CPC's 2.0 V
V_IH, where a 1N4148 leaves 2.70 V. The silicon part would work, but for
an identical part already on the board there is no reason to halve the
margin. They are easy to confuse and a meter separates them instantly --
0.15-0.35 V on diode test is the Schottky, 0.55-0.70 V the 1N4148.

So this board now does something the design did not: **two ROM cards share
the machine.**

## What rev 3 took from it

## The next revision: what rev 3 took, and what is still open

Three changes the first board argued for, one of them by failing. **Rev 3
made the first two** (`D6`, `R37`), and added `C18` at the MP3 module; the
third is still open, and stays open: rev 3 is meant to be the last
revision. See [`rev2.md`](rev2.md).

### 1. A diode on `ROMDIS` — proven necessary

`U5` is push-pull, so it holds the shared `ROMDIS` line low for as long as
the card is powered, and any other ROM card in the machine can never assert
it. A DDI-3 running Parados lost its ROM entirely. Rev 3 puts a Schottky in
the schematic, `D6` — anode on `U5`, cathode toward `J1` pin 43; a buffer
with an output enable would have done as well. See **ROMDIS** above; board
one is bodged this way and both ROMs now coexist.

### 2. A 10 kΩ pull-up on `U1` pin 1 — cheap insurance

The RP2350 brings its pads up with the pull-down enabled, so `DIR` sits low
from power-on until `cpc_bus_init()` runs, and low means the card is driving
the Z80's data bus. **No symptom has ever been observed** — the 464 boots
cleanly every time once the polarity was right — so this is hygiene rather
than a fix. Pins 1 and 20 are directly opposite each other at the top of
the package, so it costs one resistor and no layout grief. Rev 3 has it as
`R37`.


## Board 1's bring-up log

Board 1's bring-up, step by step, as it happened in October 2026. Kept for
its debugging lessons: the inverted `DIR`, the `U4` outputs that would not
drive, the worn edge connector and more. To bring up a rev 3 board, follow
[`../bring-up.md`](../bring-up.md) instead.

Each step needs only the one before it, and each has something on the host
side to check against.

0. **Confirm the module is what it says**, before anything else goes on
   the board. The module has no USB socket and no buttons of its own, so it
   goes onto the carrier first: solder `A1`, `J10` (its `VBUS` end matching
   the silkscreen), `SW1` and `SW4`, and nothing more. A blank module
   enumerates as the `RP2350` drive by itself; one already flashed needs
   `SW4` held while `SW1` is pressed and released. Then `picotool info -a`
   (it needs root or udev rules) reports the chip, the bootrom version, the
   flash size and the device's unique ID. A genuine Core2350B reports an
   **RP2350** with **16 MB**. (Corrected 2026-11-12: this step used to say
   to do it before anything was soldered to the module, which the bare
   module cannot.)

   The substitution that would actually hurt is an RP2350**A** in a board
   marked B, because this design needs 48 GPIO. **Ask the chip:**
   `SYSINFO.PACKAGE_SEL` is 0 for QFN80 and 1 for QFN60, which is the part
   telling you its own package. `picotool info -a` reports it, and so does
   the smoke test below, which needs neither root nor udev rules.

   An earlier version of this step said to toggle GP44 and GP45 instead.
   **That does not work, and it is worth knowing why:** RP2350A and RP2350B
   are the same die in different packages, so the pad logic for GP30 to GP47
   answers on both, and a read-back follows whatever you wrote whether or not
   the pin is bonded out to anything. The two honest tests are the package
   bit and an LED, because a pin that is not bonded cannot light one.

   Counterfeit RP2350 silicon is unlikely on its own terms -- it is a cheap,
   widely stocked part, and fakes cluster around expensive or scarce ones --
   but a marketplace seller shipping something other than the photograph is
   a real risk, and this check costs five minutes.

1. Power, and the chip enumerating over USB.

1a. **The smoke test**, [`firmware/smoke/`](../../firmware/smoke/) -- a UF2 with
   no DECtalk, no CPC and no passives behind it. It prints the package bit,
   the chip ID and revision, the unique board ID and a heartbeat over USB,
   then walks the LED bar and the two activity LEDs, naming each segment as
   it lights so the console and the board can be read against each other.

   It is deliberately the thing with the fewest prerequisites, because the
   question it answers is *"did I just solder for an afternoon onto a module
   that never worked?"* -- and it answers it before any of the passives are
   in. **It drives GP35 to GP45, GP32 (audio) and GP27 (`DIR`, held high) --
   and, for the serial, MIDI and clock tests it gained later, GP30 as a UART
   and GP33/GP34 open-drain -- and nothing else:** the other bus pins go to
   the '245s, and GP47 is the PSRAM chip select.

   Nothing will light until the series resistors are fitted -- `R35`/`R36`
   for the activity LEDs, `RN1`/`RN2` for the bar -- which is the cheapest
   staging there is: the console half needs no components at all.

1b. **The LED bar and the two activity LEDs.** No CPC needed, and it is the
   cheapest test on the list. Check the bar reads the right way round:
   `firmware/led_hw.c` remaps the two halves so the mode group is on the
   **left**, reading `EPS SPO AM DK SSA1`, with the socket notch also left.
   `DS1` is in a socket and will go in backwards given the chance.

   **Done on 2026-10-16, and the mapping is right.** All ten segments walk,
   left to right, reading `EPS SPO AM DK SSA1` with the notch left, so the
   `led_hw.c` remap does on hardware what the disassembly said it would.
   `D4` and `D5` both light from `GP45`. The `SSA1` segment shows no visible
   brightness loss from sharing `GP39` with the module's own LED: the two are
   parallel branches with their own series resistors, about 2 mA and a few
   mA respectively, and a pin set to `GPIO_DRIVE_STRENGTH_4MA` carries that
   without sagging enough to see.

1c. **The buttons.** `SW1` resets the card, `SW3` resets the CPC, `SW4` plus
   `SW1` reaches the bootloader.

2. Audio: `sp0256/host/render_wav` produces the same WAV the board should.

2b. **The analog path, which step 2 does not touch.** `render_wav` validates
   the firmware, not the filter, the buffers or the trimmers. Fit `LK1`/`LK2`
   **or** `U6`, never both. Then walk `SW2`'s three switches and confirm each
   does what the silkscreen says — **its poles were wired 1-2/3-4 in an
   earlier draft**, which would have shorted the buffer output to ground, and
   the corrected 1-6/2-5/3-4 pairing was unconfirmed until this step was
   first run. Set `RV1` for line level and `RV2` for injection level.

   **Nothing on the card can make a sound by itself**, which is what used to
   block this step: `main.c` has no console and speech only ever starts from a
   CPC write. (Since then `main.c` has a USB console and a boot greeting --
   README.md has the table.) So `firmware/smoke/` generates its own, on GP32,
   through the same 8-bit PWM at the same 586 kHz carrier and 22050 Hz rate
   the real mixer uses — `t` for a 1 kHz tone, `v` to hold one while a trimmer
   is turned, `g` for a stepped sweep to 10 kHz, `m` to park at mid-scale.
   GP32 is safe on a part-built board because it drives `R1`/`R2` into `U6`
   and nothing else; there is no second driver on that node.

   **Done on 2026-10-16, and the chain works.** With `U6` fitted and
   `LK1`/`LK2` bare, a full-scale 1 kHz tone came out of `J9` clean on the
   first attempt, and the stepped sweep held level from 100 Hz to 10 kHz with
   nothing buzzing or rasping on any step. So the PWM, the `R1`/`R2` and
   `C1`/`C2` filter, both of `U6`'s followers, `C3` and `RV1` are all good,
   and `RV1` is set. What is left of this step is `SW2`'s pole pairing and
   `RV2`, which cannot be set until there is a CPC to inject into.

   **`SW2` was metered the same day and is right.** All four checks pass:
   pin 7 to ground open in every combination, `C2`'s lower plate to ground
   following `SW2.2`, `U6` pin 7 to `R18` following `SW2.1`, the `R23`/`R24`
   junction to `C17` following `SW2.3`, and no switch disturbing another.

   **Check `SW2`'s pairing with a meter, not by ear.** Both filter poles are
   at 15.9 kHz, so `SW2.2` is only 0.4 dB of difference at 5 kHz — inaudible,
   and no basis for deciding whether the poles are wired right. Continuity
   from `C2`'s lower plate to ground with the board unpowered answers it
   outright. `m` then gives the DC check: 1.65 V at `F` and at `U6`'s outputs,
   0 V the far side of `C3` and `C15`.

3. The CPC bus, reading and writing `&FBEE` — the first thing no host test
   can stand in for, and where `cpc_bus.pio` gets its first real test.

   **Passed on 2026-10-16, against a CPC 464.** `PRINT INP(&FBEE)` returns
   **128**, the idle status byte for the power-up mode, and the READ LED
   blips with it. The write watcher had caught over four million bus cycles
   by then and was decoding their addresses correctly.

   Three faults stood between the first attempt and that number, and they
   are worth keeping because none of them could have been found by reading
   the code:

   * **`U1`'s DIR polarity was inverted** -- see *`U1`'s direction reads
     backwards*. The card drove the Z80's data bus continuously and the 464
     showed the grey screen of death.
   * **The read responder could never match an address.** `cpc_io_read`
     does `in pins, 16` and compares against the port number, but the state
     machine was configured to shift its ISR **right**, which puts incoming
     data in the MSBs -- leaving `addr << 16` against a plain `0xFBEE`. The
     write watcher uses the same setting harmlessly because it does
     `in pins, 32`, where a full-width `IN` fills the register either way.
     Side by side the two programs look consistent, which is exactly why
     this survived review.
   * **`U4` pins 15-18 were not soldered.** Four consecutive pins, so
     `/IORQ`, `/RD`, `/WR` and `/ROMEN` never reached the Pico at all,
     while `/RSET` on pin 14 worked perfectly and every other buffer on the
     board was fine. The CPC's reads returned its own floating bus, which
     reads as a plausible-looking number and wastes an evening.

   **The tool that found the third one is worth keeping: `d` on the USB
   console.** It reports the live control lines, what the write watcher has
   seen, each read SM's program counter, and -- the decisive one -- whether
   each of `U4`'s outputs is actually *driving* its pin or merely floating
   under the RP2350's own pull-up. A '245 output beats a 50 kΩ pull, so
   flipping the pull and watching whether the level follows separates a
   dead output from a live one in software, with no scope and no magnifier.
   That is what turned "the bus does not work" into "`U4` pins 15 to 18",
   in one command.

3b. **Injection into the CPC's SOUND pin**, which needs both the bus and the
   analog path, hence its place here. `SW2.1` for the card's own audio and
   `SW2.3` for the MP3 module's.

   **Works, 2026-10-16.** The first speech came out of the 464's own
   speaker with `SW2.1` closed, which is the authentic SSA-1 arrangement --
   the original injected into the CPC's sound chip too.

   **Set `RV1` against speech, not against the test tone.** The smoke
   test's `t` and `v` play a full-scale sine and SP0256 speech averages
   well below it, easily 10 to 15 dB, so a level set against the tone will
   be low for speech. Use the tone to prove the path and set the level with
   the card actually talking.

   On the bench the line out did seem silent at first while the CPC's
   speaker was clear -- but the cause was the amplifier's own mixer
   channel, not the card and not `RV1`. Worth saying because the symptom
   points straight at the board and the board was blameless: before
   suspecting `RV1`, check the cable, the input selector and every gain
   stage between `J9` and the speaker.

   Neither output is switched. `J9` runs `U6` pin 1 through `C3`, `RV1` and
   `R16`/`R17` with nothing gating it, so if the CPC can hear the card, the
   line out carries the same audio by construction -- both come from `F`.

4. Speech: SSA-1 mode, then DECtalk.

   **SSA-1 spoke on 2026-10-16, on a CPC 464.** The first words were typed
   straight into BASIC in direct mode:

   ```basic
   OUT &FBEE,27:OUT &FBEE,7:OUT &FBEE,45:OUT &FBEE,53
   ```

   `HH1 EH LL OW` -- "hello" -- out of `J9`, in the power-up `&E2` mode,
   through the SP0256 emulation and the whole analog chain. That one line
   proves the write half of the bus as well: in an SP0 mode any byte below
   `&80` goes to `sp0256_speak_push`, so a port write and speech are the
   same test. The `OUT` path had not been exercised until then -- the
   `matched writes` the console had been counting were ROM selects, which
   share the same counter.
5. LambdaDrum, after uploading a kit with `&FE`.

   **Done on 2026-10-21, and the `&FE` upload was not needed to do it.** That
   step as written tests the upload protocol, the flash store, the engine, the
   mixer and the analog chain all at once, so a silence could be any of five
   things. `firmware/drum_kit.c` generates the same five-voice kit the host
   renderer uses -- kick, snare, hat, tom and a pitched tone -- directly into
   the store from the USB console, which isolates everything except the
   protocol. `k` builds it, `t` plays a pattern, `y` plays a scale in note
   mode. The `&FE` wire format is now a separate question, which is how every
   other step here is staged. **`DRUMUP.BAS` on the demo disc is that
   question**, and only that one -- it never plays a note. It uploads a
   512-byte pattern with `&F9` (the quiet upload; `&FE` is the same but plays
   the page back), reads it back with `&F7` and compares. The pattern is
   `(i * 7 + 13) MOD 256`, and 7 being coprime with 256 it covers every value
   twice over, `&FF` and `&EE` included -- the two that an escape slip or a
   starved read would turn up as. It uses page 255 and puts the original
   contents back afterwards, so it cannot cost you a loaded kit: a page write
   is a read-modify-write of its whole 4 KB sector, so the fifteen neighbours
   survive it too.

   **`DRUMCHK.BAS` is the one to run first**, because it answers the question
   this step kept running into. `DRUMMER`, `DRUM8` and `SEQ` all play silence
   when the store is empty, and that silence looks exactly like a broken
   engine, mixer or bus. `DRUMCHK` reads a page back over the bus and says
   whether there is anything in it, touching nothing. Page 1 of the built-in
   kit starts `7F 85 8B`, which is the signature recorded below.

   One thing to know before writing either from BASIC: a page is 512 bytes
   and **every one of them has to be read**. The card keeps serving store
   bytes in place of the status byte until the count runs out, so stopping
   early leaves it mid-stream.

   The flash store ran on hardware for the first time and is right: page 1
   reads back `7f 85 8b`, silence then rising, which is the opening of the
   45 Hz kick at full envelope. So `ld_store_write`, the erase and program,
   and parking core 1 through `multicore_lockout` all work -- the last of
   those being the one that would have hung the card outright had
   `dectalk_speak.c` not already made core 1 a lockout victim.

   Measured: `drum peak 32512` with DECtalk and the SP0256 both at zero, and
   **0 underruns across 638 buffers** while the scale played. The 97 underruns
   standing on the counter all predate it -- the boot greeting and the XIP
   stalls of the kit build itself, which is exactly when they are expected.

   **One bug, found by reading rather than by listening, and it would have
   been easy to misdiagnose by ear.** `ld_init()` was never called from the
   firmware at all. `out_rate` kept its file-scope default of 11025 while the
   mixer consumes at 22050, and the voice increment is
   `(rate << 16) / out_rate` -- so every sample would have played exactly an
   octave sharp and half as long. Nothing on the host can catch it, because
   `drum_demo` calls `ld_init()` with its own rate; and this file explains
   that the mixer runs at 22050 *because* of LambdaDrum, which makes the
   omission easy to read past. An octave is the kind of error that sounds
   plausible on a synthesised kit.

   So it was not accepted by ear. `u` on the console triggers the tone voice
   at its own root note and times how long the voice stays active: 13 pages at
   16 kHz is 6656 bytes, which must last 416 ms, and would have lasted 208 had
   the rate been wrong. Measured **415, 418 and 410 ms** over three runs. That
   confirms the output rate, the pitch arithmetic and the 16.16 accumulator at
   once, and the check is cheap enough to keep.

   **Two things still open on this stage.** The `&FE` upload has not been
   exercised on hardware -- the kit now reaches flash without it, so the wire
   format is untested rather than broken. And the sample table that note mode
   needs is RAM-only: `drum_kit.c` repopulates it with `ld_set_sample()`, but a
   power cycle leaves the sample *data* in flash with nothing describing it, so
   `y` and `u` answer "build it first" after a reset even though the kit is
   still there. `docs/stage5-lambdadrum.md` always said that table belongs in
   flash, uploaded once; it is simply not there yet.

   (Since then: the table is in flash -- `ld_table_load()` in `drum_store.c`
   restores it at boot, verified by reflashing, see `stage5-lambdadrum.md` --
   and `&F9`, the quiet half of the same wire format, runs on hardware every
   time `GHOST.BAS` does its `|PCMUP`. A `DRUMUP.BAS` result for `&FE` itself
   has not been written down.)
6. Serial, with an FTDI cable before an MP3 module.

   **Done on 2026-10-16 -- half of it until there was an SD card in the
   module.** `firmware/smoke/` gained `y` to probe the YX5300, `j` to play
   track 1, `n` to stop and `u` as a bare serial monitor on GP31. What is proven: the module is powered
   and its TX is wired, because GP31 idles HIGH -- `R22` pulls that pin to
   ground with nothing attached, so a high there is the module holding its
   own TX up through the divider -- and the UART is on the right pins.

   **The trap, which cost a flash to find:** on RP2350 `GP30`/`GP31` carry
   the UART on **funcsel 11, `GPIO_FUNC_UART_AUX`**, not funcsel 2. Asking
   for `GPIO_FUNC_UART` lands on `UART0 CTS`/`RTS` and sends nothing, with
   no error anywhere. The probe prints the funcsel back for exactly that
   reason. Same family of trap as the I²C pins, same cause: these are high
   GPIOs whose function map is not the one GP0-GP29 teaches.

   **This module never transmits, and that is the headline.** With a card
   in it, it obeys everything -- play, shuffle, next, previous, pause,
   resume, volume -- and sends back nothing at all: zero bytes, with no
   framing or overrun errors, to commands with the feedback flag set either
   way and to `0x48`, `0x42` and `0x4b`, which are queries and ought to
   answer regardless. Its TX pin is decorative.

   For an hour that looked exactly like a dead receive path, and was
   nothing of the kind. **Playing a track is what proved the link.** The
   lesson is worth more than the finding: on a module that may not answer,
   reach for the thing you can hear before the thing you have to wait for.
   An earlier version of this entry recorded "a YX5300 with no card is
   mute" as if it were about the card; the card was never the point.

   It costs the design nothing, because `&F1` is a transparent pipe and the
   CPC owns the conversation -- nothing in the firmware waits on an
   acknowledgement. But anything written later against this module must not
   either, and must not treat silence as failure.

   `firmware/smoke/` now also reports **raw bytes and UART error flags**
   when no frame parses. Reporting "no frame" as "no byte" is how a module
   that is answering gets blamed for a fault it does not have.

   **The summing node works, and was tested with both sources at once.**
   With the module's headphone jack cabled into `J8`, a track playing and
   the card's own 1 kHz tone held at the same time came out of `J9`
   together, each clearly audible. That proves `J8`, `R25`/`R26`,
   `R16`/`R17` and the summing node itself -- the one part of the output
   section nothing had touched until then -- and it is the first time this
   card has mixed two sources.

   Expect the MP3 to arrive about **6 dB down**. `R25` is 10 kΩ in series
   and `R16` runs from the same node back to `RV1`'s wiper, which `U6`
   holds at low impedance, so it shunts: a resistive mixer attenuates, and
   that is the cost of not having a second buffer. **`RV1` does not affect
   the MP3 level at all** -- it is the divider feeding `R16`/`R17` only --
   so the module's own volume command is the only control on that path.
   Around 24 of 30 matched the card's level on the bench.

6b. **MIDI in and out.** `OK1`'s current loop, `D2` across its LED, and the
   DIN wiring — `J6` pins 4 and 5 are the easiest thing on this board to get
   backwards. MIDI out first, since it needs only `R14`/`R15`; then in.

   **Both directions work, 2026-10-16, against a microKORG.** `z` plays a
   C major scale out of `J7` and the synth sounded it, so `R14`/`R15` and
   the 3.3 V loop drive someone else's optocoupler correctly -- about 3 mA
   is enough (the arithmetic is under MIDI, above). `Z` listens on `J6`
   and decoded note on and note off on channel 1 with the right note
   numbers and varying velocities, which is `R19`, `OK1`'s LED, `D2`, the
   6N137 and `R20` all passing live data.

   **Leave active sensing on.** A synth emits it constantly -- 520 of the
   787 bytes in that run -- and it is the cheapest proof-of-life the
   receive path has: bytes arriving before anyone touches a key means the
   opto works. `Z` counts realtime bytes separately and says so, because a
   bare byte count with no decoded message reads like a failure when it is
   the opposite.

   One consequence of the shared UART: sending MIDI at 31250 also reaches
   the MP3 module's RX, which is expecting 9600. It sees framing noise and
   ignores it, but it is worth knowing before the module does something
   unexpected mid-test.

6c. **The clock.** `J5`, the DS3231 on I²C via `GP33`/`GP34`, with its
   battery fitted and `32K`/`SQW` clipped off. It mounts on the back, so
   check the pin order against the module's own silkscreen before power.

   **Done on 2026-10-16.** `firmware/smoke/` gained a bit-banged I²C master
   for it — `c` scans the bus, `d` reads the clock, `k` sets it from seven
   BCD bytes sent after the key, which keeps the date out of the binary
   where it would go stale. The scan found both devices a ZS-042 should
   carry, `0x68` for the DS3231 and `0x57` for the AT24C32 beside it. The
   clock read `2000-01-01 00:23:09` — the power-on default, already 23
   minutes in, so it was ticking from the moment the battery went in. Set
   from the host, it read back exactly and then advanced in step over
   successive reads. **It then survived a full power cycle** -- USB pulled
   for ten seconds -- and came back reading the host's time to the second,
   so the LIR2032 is doing its job and the module's `32K`/`SQW` clipping
   did it no harm. This step is done on the hardware side. What is left is
   software: the firmware's own driver, against `ls4_rtc.c`'s weak hooks,
   which nothing has overridden yet. It must bit-bang, for the reason in
   The clock's header. (Since then: `firmware/ls4_rtc_ds3231.c` overrides
   them, bit-banged, and the demo disc's `RTC` passed in the 2026-11-04
   regression pass.)

7. The ROM, with the normal DMA build. (This step used to say
   `-DROM_HW_CPU_LOOP=ON` first, to prove the gate, the wiring and the image
   before the DMA chain was trusted -- that build hangs a live CPC; see
   below.)

   **First attempt, 2026-10-16. The ROM is selected, and answers too late.**

   What works: a 16 KB image loads into a slot over USB and reads back with
   its header intact; a slot takes a ROM number and persists it; the CPC's
   ROM scan reaches the card; and the DMA build does not disturb the machine.
   TFM's `LS3.ROM` — a real background ROM, type 01, name table at `&C0F6`,
   79 RSX commands — sat in slot 0 as ROM 6 throughout.

   What does not: the CPC never accepts it. The instrumentation says why:

   ```
   last numbers asked for: 6 0 5 0 4 0 3 0 2 0 1 0 7 0 7 0
   ROM selects seen: 174, of which ours: 2
   ```

   That is the firmware walking its ROMs down from 6 to 1, returning to ROM 0
   between probes, then 7 twice for AMSDOS. **ROM 6 is asked for and the card
   matches it.** It is simply not ready in time.

   **`ld_rom_select()` runs in the main loop, and that loop is 4.43 µs a
   pass** — measured, not estimated. The CPC does `OUT (&DF00),6`, enables
   the upper ROM and reads `&C000` within a few microseconds. Worse, the
   write watcher pushes its captured word only when **`/WR` rises**, so the
   select is not heard until the OUT has finished. Then `ld_rom_point_at()`
   stops the state machine, clears its FIFOs, re-primes Y and restarts it.
   The responder arms after the header read is over, and the next select
   disarms it again.

   **That conclusion was wrong, and the measurement says so.** Moving the
   select into a PIO interrupt also made it possible to time the thing
   nobody had timed: a select arms a falling-edge interrupt on `/ROMEN`, and
   the first edge with A15 high stops the clock. The answer is **17 to 20
   µs** — the CPC leaves the better part of twenty microseconds between
   `OUT (&DF00),n` and reading `&C000`. The old 4.43 µs main loop fitted
   inside that four times over. **Timing was never the fault**, and the
   argument above was confident, detailed and mistaken.

   The interrupt earned its place anyway: `polls that found a FULL fifo`
   went from 78 to **0**. The PIO's four-deep RX FIFO really was overflowing
   and discarding cycles, which is what had been eating the odd allophone.

   **The first real fault was in the DMA chain.** Both channels were given
   `TRIGGER_SELF`. That is right for `ch_addr`, which nothing else triggers
   and which must re-arm and wait on the PIO's RX DREQ. It is wrong for
   `ch_data`: that one is triggered by `ch_addr` writing its read-address,
   and on RP2350 a written `TRANS_COUNT` is a RELOAD value copied into the
   live counter on every trigger, so a plain count of 1 already re-arms it.
   With `TRIGGER_SELF` it re-triggered itself as well and, `read_increment`
   being false, transferred the **same byte** again and again until the TX
   FIFO filled. The console showed it exactly: **one byte served, `tx=4`**.

   Fixed, the chain went from **1 byte served to 15**, and `tx` idles at 0.

   **The second fault: the state machine resumed mid-program.**
   `ld_rom_point_at()` disabled it, set `Y`, and re-enabled -- but a PIO
   state machine stops at whatever instruction it was on and **resumes from
   there**, not from `.wrap_target`. It is disabled at a moment of the
   Z80's choosing, so it could restart halfway down the program: at `pull
   block` with an empty FIFO, or at `out pins` with stale data. It now
   restarts the machine and jumps the PC back to the wrap target.

   The same reasoning says it can be stopped *mid-answer*, with the data
   pins driven and `ROMDIS` asserted by the side-set, leaving the card on
   the CPC's data bus while deselected. Both are now forced back by hand on
   disable.

   **Still not accepted, and the counters are the thing to carry forward.**
   The console now reports the upper-ROM reads the CPC asked of us against
   the bytes the DMA chain served, which separates "missing reads" from
   "wrong data" -- indistinguishable from the CPC's side. The last readings
   were **5 asked / 2 served**, then **3 asked / 2 served** after the PC
   fix.

   Two things to chase from there. First, the CPC asks for very few reads
   per probe -- two or three, where a header is six -- which is what giving
   up after a bad byte 0 looks like. Second, **`ROMDIS` is asserted by
   side-set on `out pindirs`, several instructions after `/ROMEN` falls**,
   so the internal ROM is still enabled at the start of the cycle and the
   CPC may be latching its byte, not ours. That ordering is the next thing
   to question.

   The select-to-read gap is **13-140 µs** across the readings, so there is
   no timing pressure anywhere in this.

   ### The responder never turned the buffer round

   **The data bus is buffered by `U1`, whose direction is `GP27`, and
   `rom_emu.pio` never touched it.** It fetched the right byte -- the
   console proved the address was offset `+0`, the first byte of the image,
   with the correct value `01` in it -- drove that onto GP0-GP7, and the
   buffer was still pointing CPC-to-Pico. Nothing ever reached the machine.
   Once `ROMDIS` was being asserted properly it got worse, because the CPC's
   own ROM was silenced too, so it read a bus nobody was driving.

   Every earlier fix was real and none of them could have helped: they were
   all upstream of a byte with nowhere to go.

   **The fix costs a PIO block.** One GPIO has one owner, so the ROM
   responder has to live in the same PIO as the I/O read responders, which
   also drive `DIR`. That is four state machines and, after trimming, 32
   instructions exactly -- 17 for the read responder and 15 for the ROM. The
   write watcher moved to **PIO2**, which RP2350 has and RP2040 does not.

   The trimming found two instructions in `cpc_io_read` that only ran once
   (`pull block` / `mov y, osr`, now done from C with `pio_sm_exec`, the way
   `rom_hw.c` already did it) and one redundant `wait` at the end of each
   program -- the same fall-through bug in both, where answering a read and
   then falling into "sit out the rest of the cycle" blocks until the *next*
   cycle ends, losing a read that has already begun.

   **The CPC now executes code out of the card.** 74 bytes served against 45
   counted reads, at offsets `+16 +17 +18` walking the jump block and
   `+796 +797 +798 +799 +800` running straight through code. It reads the
   header, accepts it, and calls the ROM's initialisation.

   ### Step 7 passes: a ROM runs

   **2026-10-18.** `Frost_Byte.rom` -- a 1986 game, a background ROM with
   one RSX command -- was loaded into slot 0 over USB, armed as ROM 1, and
   `|FROSTBYTE` at the BASIC prompt **runs the game**. Sixteen kilobytes of
   Z80 code executing out of the card's flash, across a bus interface
   written in PIO, with the image delivered by serial.

   The counters while it runs: **16430 bytes served against 16670 reads
   asked**, and the addresses fetched read `+65 +66 +79 / +65 +66 +80 /
   +65 +66 +81` -- a tight loop with a moving index, which is what a game's
   main loop looks like from underneath.

   **Using a game ROM is what made the difference**, and it was the right
   instinct: it isolates the ROM emulation from everything else. A game ROM
   reserves memory at init and returns, so it exercises the header read, the
   accept, the init call and sustained execution without ever touching
   `&FBEE`. `LS3.ROM` had been testing the bus *and* the protocol at once,
   and failing in a way that could not distinguish them.

   **Two ROMs, live at once.** `Frost_Byte.rom` in slot 0 as ROM 1 and
   `DKSPEECH.ROM` -- the DK'tronics speech driver, `'SET UP'`, nine RSX
   commands -- in slot 1 as ROM 2. The DK'tronics ROM **announces itself at
   boot**, so its init runs and returns properly, and `|FROSTBYTE` still
   works beside it. Both images went over USB in about a second each.

   That is eight slots of expansion ROM on a card bought for speech, with no
   programmer, no EPROM and no opening the case -- and nothing else in the
   LambdaSpeak line can do it.

   **And `|SAY` speaks.** With the card put into `&E1` first -- DK'tronics
   reports `SBY` and `/LRQ` in the opposite bits to the SSA-1, so the ROM
   misreads the status until the mode is switched -- a 1985 DK'tronics
   driver detects the hardware, initialises it and talks through the
   emulated SP0256. The ROM is being served out of the same card it is
   driving.

   That is the whole stack at once, and it settles a question: the SP0256
   emulation and the status encoding are compatible with period software,
   not merely with our own test programs. Where a game like *Alex Higgins'
   World Pool* fails to find the hardware, the fault is in the
   particulars of its detection and not in the emulation -- its probe reads
   the port sixty-odd times, writes allophone `00` (`PA1`, a pause), reads
   twice more and gives up, which the protocol log shows outright.
   (Since then: on 2026-11-05 World Pool found the card in SSA-1 mode and
   spoke throughout, SHIFT+S for full speech -- the read-path fixes that
   brought Roland in Space up brought it up too.)

   **`LS3.ROM` still hangs in its init.** That was written up as a protocol
   question rather than a bus one. Disassembling the init on 2026-10-22 says
   the opposite, and rules the protocol out entirely.

   Its init is thirty-odd instructions and does two things. First it
   checksums itself: `ld hl,#C000`, then `add a,(hl)` eight times per pass
   until HL wraps, so **16384 consecutive reads of our ROM emulation**, and
   the sum less the last byte must equal the last byte. Our copy of the
   image satisfies that -- sum `6E`, last byte `B7` -- so a failure is ours,
   and it prints "LambdaSpeak III-ROM: Checksum error!" and returns with
   carry clear rather than hanging.

   Then it reads `&FBEE` exactly once:

       C346  in a,(c)          ; BC = &FBEE
       C348  inc a             ; zero if it read &FF
       C349  jr z,#C354        ; accepted
       C34B  cp #79            ; i.e. it read &78
       C34D  jr z,#C354        ; accepted
       C34F  ld hl,#C3BA       ; neither: a different message
       C352  jr #C357
       C354  ld hl,#C3E7
       C357  call #CB0A        ; print whichever
       C35A  scf               ; initialised, EITHER WAY
       C35D  ret

   `&FF` is an absent card and `&78` is a real LambdaSpeak III. We answer
   `&BF`, which is neither -- and it does not matter: both paths reach the
   same `scf`, and the only difference is which line it prints. There is no
   loop here, no poll, and nothing to disagree about. The status byte is not
   the blocker, and neither is `&C9` returning 40.

   So the hang is not in this code, which left our ROM emulation
   mis-serving a byte -- or simply a bad image in flash, since that checksum
   is the reason this ROM finds a bad byte where `DKSPEECH.ROM` cannot: its
   init reserves memory and returns, while this one pulls 16 KB through the
   emulation back to back. One wrong byte in sixteen thousand is enough.

   ### It works -- 22 Oct 2026, 18:30

   `LS3.ROM` initialises and `|LSHELP` answers. The card's own report:

       slot 1: answers to ROM 1  header 01 01 03 01  name table c0f6
                                 sum32 002c966e  ls3-selfsum ok
       the file:                 sum32 002c966e

   So the image in flash is byte-identical to the file, its own checksum
   arithmetic passes on it, and the CPC got all 16384 reads it needed. The
   emulation is good for a back-to-back 16 KB pull, which is the hardest
   thing anything has asked of it.

   **What fixed it is not established, and the honest answer is that it was
   probably never the bus.** What changed is that the image was uploaded
   again, through the rewritten loader, which waits for the card to go quiet
   before writing flash -- `multicore_lockout_start_blocking()` parks core 1,
   and the previous uploader did not wait. That is a hypothesis and not a
   measurement: the checksum report is from the same afternoon, so the
   checksum of whatever was in that slot before was never recorded, and it
   cannot be now. The one thing worth taking from it is that `ls3-selfsum`
   exists precisely so the question is answerable next time.

   Today's starvation-gate fix is the other candidate and is the weaker one:
   it is in the speech-port read path, while ROM reads are served by their
   own state machine and DMA chain. `LS3.ROM`'s single `in a,(c)` on `&FBEE`
   does go through the fixed path, but a starved read there returns `&EE`,
   which `inc a` and `cp #79` both decline -- and both branches reach the
   same `scf`, so even that could not have stopped it initialising.

   ### What a working project does differently

   `mattcallow/CPC_PICOROM` is a Pico CPC ROM emulator that works, and
   reading it corrects two assumptions in this design.

   **It does not use PIO or DMA to serve bytes at all.** `emulate()` is a
   tight `while(1)` on **core 1**, `__not_in_flash_func` so it runs from
   RAM, with the chip overclocked to 250 MHz -- the comment reads *"pick the
   lowest freq that works reliably"*. Each pass reads every GPIO at once,
   and if `/ROMEN` is low it drives the bus straight from a RAM array
   indexed by the address bits. So a CPU can do this, given a core that does
   nothing else. Our `ROM_HW_CPU_LOOP` failed because it went through the
   *main* loop, which also runs the audio mixer; that is not the same thing
   at all.

   **The ROM-number test lives inside the serving path**, as
   `if (rom_bank == NO_ROM) release;`. There is nothing to arm or disarm, so
   none of the faults this card has had -- a state machine resuming
   mid-program, bytes missed after the first of a selection, the bus left
   driven while deselected -- can arise there. Every one of ours came from
   enabling and disabling a state machine around the selection.

   **And `ROMDIS` on their board is tied to 5 V**, permanently asserted,
   because the Pico supplies the lower ROM and every upper ROM. That is not
   available to us, since the whole point here is coexisting with the
   machine's own ROMs and a disk interface. But it says plainly that nobody
   drives `ROMDIS` per read cycle.

   **Which is what this card was doing.** `ROMDIS` came from the PIO's
   side-set, asserted on the `out pindirs` that turns the data bus round --
   several instructions after `/ROMEN` falls. `ROMDIS` has to be true for
   the *whole* of a read: assert it late and the machine's own ROM is still
   enabled at the start of the cycle and drives the bus itself, which is
   exactly what "byte 0 reads wrong and the CPC gives up after two or three
   reads" looks like. It was then made a plain output, held for as long
   as one of our slots was the selected bank -- and that crashed the CPC,
   because `ROMDIS` also silences the lower ROM the firmware runs from. Since
   2026-10-18 it is side-set on the first instruction of `upper`, about 13 ns
   after `/ROMEN` falls, and lasts exactly one upper-ROM read -- see
   `sp0256/src/rom_emu.pio`.

   **`-DROM_HW_CPU_LOOP=ON` cannot be used against a live CPC**, which this
   step's own instructions got wrong. It hands the address to the main loop
   and waits for the byte to come back:

   ```c
   uintptr_t p = (uintptr_t)pio_sm_get(rom_pio, rom_sm);
   pio_sm_put(rom_pio, rom_sm, *(const uint8_t *)p);
   ```

   A Z80 memory read allows about 250 ns; the loop comes round every 4.43 µs
   at best. Tried first, as instructed, it hung the 464 solidly — the card
   asserting `ROMDIS` and then failing to supply a byte. It is good for
   proving the PIO sees addresses on the bench, and nothing more.

   **Loading a ROM is `ROM` on the USB console** (a bare `R` then): a slot
   byte, a ROM-number byte, then 16384 bytes. `n` prints the slots, their
   numbers, each image's header, the select log and the loop period. A ROM
   number of **255 disarms a slot**, which is how the machine was recovered
   from that hang without touching the hardware. Images arrive at run time and
   are never committed or built in — the ROMs people run on this card are not
   ours to ship.

Steps 1b, 1c, 2b, 3b, 6b and 6c were added on 2026-10-02, when the original
seven turned out to leave the LED bar, the buttons, the whole analog path,
MIDI and the RTC untested by anything.
