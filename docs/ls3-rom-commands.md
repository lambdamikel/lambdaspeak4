# What LS3.ROM actually sends
TFM's LambdaSpeak III driver ROM offers **79 RSX commands**. Every one is a
thin wrapper that writes a command byte to `&FBEE` -- `|SAYTIME` is literally
`ld a,#DD : jp #C48B`, and `#C48B` is `ld bc,#FBEE : out (c),a : ret`. So the
whole command surface decodes statically out of the jump block, without a CPC
and without guessing.

Taken from `LambdaSpeak3/cpc/tfm/LS3.ROM`, 2026-10-22, with the vector head
repo's `tools/dz80.py`. Our side is every `LS4_CB_*` in `ls4_proto.h` plus
every literal `case 0x..:` in `ls4_proto.c`: 56 bytes at the time of writing,
60 since `#C2`, `#C3`, `#C5` and `#C6` (more since 2026-11-05, below).

## Since 2026-11-05: LambdaSpeak 3's bytes mean what they meant

The divergence below was resolved in the firmware, not left to the ROM. *The
Wrath of the MCPC*'s LambdaSpeak version opens like most programs for
LambdaSpeak 3 -- `&FF`, `&E8` (confirmations off), `&EF` (Epson), `&AD`
(volume), `&EB` (non-blocking) -- and this card took `&E8` for "collect a
line for the SP0256 rules". That swallowed `&EF` and the rest, left the card
in SSA-1 SP0, and the game's English came out as SP0256 allophones.

So every byte LambdaSpeak 3 defines now does what it did there, as far as
this card can:

| byte | LambdaSpeak 3 | here |
| --- | --- | --- |
| `&E8` / `&E9` | confirmations off / on | the same: the card's own spoken messages (and `&C3`) |
| `&EA` / `&EB` | blocking speech on / off | accepted and ignored -- the card cannot halt the Z80 |
| `&C3` | speak the current mode | the same, in LambdaSpeak 3's words |
| `&C5` | port echo test | accepted, not implemented |
| `&C6` | sing *Daisy* | accepted, not implemented |

`&FF` turns confirmations back on, as LambdaSpeak 3's restart did.

**The voices, too.** LambdaSpeak 3 had one speech chip, the Epson S1V30120,
which is Fonix DECtalk 5 with an Epson front end; its "DECtalk" and "Epson"
modes were that chip with two parsers. `&Bn` picked the chip's voice n-1, and
the chip numbers them its own way -- 0 Paul, 1 Harry, 4 Dennis, 8 Wendy in its
Message Protocol Specification (figure 15; `manuals/id001875.pdf` in the
LambdaSpeak 3 repository), and 2 Betty, 3 Ursula, 5 Kit, 6 Frank, 7 Rita on
Parallax's Emic 2, the same chip. This card used DECtalk's own order until
2026-11-05, so Wrath's MCPC (`&B2`) spoke as Betty instead of Harry, and its
Bit (`&B4`) as Frank instead of Ursula.

| `&Bn` | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| voice | Paul | Harry | Betty | Ursula | Dennis | Kit | Frank | Rita | Wendy |

**And the Epson parser.** In `&EF` mode the chip read text-message icons out of
the text (specification, 5.8.1.4). `:-)X` selects voice X (`&B` X+1) for the
rest of the line, and becomes DECtalk's `[:n]` here -- Wrath starts every line
with one. The others, `\/` and `/\` (pitch), `>>` and `<<` (rate), `__`
(emphasis) and `##` (whisper), are removed rather than rendered: the
specification gives no step sizes. `&EE` DECtalk mode passes text through as
the chip's DECtalk parser did.

What this card adds lives behind `&D0`, which LambdaSpeak 3 never sends:
**`&D0`, sub-command, argument** -- three bytes, always.

| sub | argument | what | was |
| --- | --- | --- | --- |
| `&00`-`&07` | ROM number | which CPC ROM number a slot answers to (`\|ROMNUM`) | -- |
| `&40` | 0 | then text and a CR: speak it with the NRL rules (`\|SPO`) | `&E8` |
| `&41` | 0 | then text and a CR: hand the allophones back (`\|PHON`, the vector head) | `&E9` |
| `&42` | 0 | MIDI mode, the Ultimate MIDI Card's way (`\|MIDI`) | `&EA` |
| `&43` | 0 off, 1 on, 2 silence | PlayCity (`\|PLAYCITY`, `\|PCOFF`) | `&C3` |
| `&44` | 0 | PlayCity's state, as a getter (`\|PCINFO`) | `&C6` |
| `&45` | 0 off, else on | the bus activity LEDs (`\|BUSLED`) | `&C5` |
| `&80`+n | slot | the flash disc library | -- |

A byte of `&80` or above also ends a `&D0 &40`/`&41` line that never got its
carriage return, and is obeyed: the rules only read text.

Not changed: `&C7` is still the short-getter handshake here where it was the
HAL 9000 quote there -- see `read-triggered-handshake.md`.

## The &E8-&EF block, where we diverged (as of 2026-10-22)

| byte | LS3 | ours | same? |
| --- | --- | --- | --- |
| `#E8` | `|CONFOFF` | SAYSPO | **no** |
| `#E9` | `|CONFON` | GETSPO | **no** |
| `#EA` | `|BLOCKON` | MIDI | **no** |
| `#EB` | `|BLOCKOFF` | -- | -- |
| `#EC` | `|DKTRONICS` | DK_EMU | yes |
| `#ED` | `|SSA1` | SSA1_EMU | yes |
| `#EE` | `|DECTALK` | DECTALK | yes |
| `#EF` | `|LAMBDA` | EPSON | **no** |

Four of those eight mean different things on the two cards, and one of them
matters a great deal:

- **`#E9` is `|CONFON` to LS3 and `GETSPO` to us.** Ours starts collecting a
  line of text and swallows everything the CPC writes until a carriage return,
  then hands back allophones. An LS3 program turning confirmations on puts this
  card into text-collection mode, and every command after it is eaten as text.
- **`#EA` is `|BLOCKON` to LS3 and `MIDI` to us**, so the same mistake puts the
  card into MIDI mode and the following bytes go out of the UART.
- `#E8` is `|CONFOFF` against our `SAYSPO`, and `#EF` is `|LAMBDA` against our
  `EPSON`.
- `#EC`, `#ED` and `#EE` do agree: DK'tronics, SSA-1 and DECTALK modes.

## LS3 commands this card has no case for

| byte | RSX |
| --- | --- |
| `#C3` | `|SPEAKMODE` |
| `#EB` | `|BLOCKOFF` |
| `#C8` | `|SPEAKINFO` |
| `#C6` | `|DAISY` |
| `#C2` | `|PCMTEST` |
| `#01` | `|LSINIT` |
| `#01` | `|LSINIC` |
| `#F3` | `|XBLKON` |
| `#F4` | `|XBLKOFF` |
| `#F2` | `|GETFMODE` |
| `#F2` | `|BIGWATCH` |

`|PCMTEST` is the one Mike found: it sends `#C2`, which is not a command here,
and it sits between `#C0` and `#C1` -- `DRUM_HZ` and `DRUM_NOTE` -- both of
which expect a parameter byte to follow. "does nothing or resets" is what an
unclaimed byte next to two parameter-taking ones would look like.

`|LSINIT` and `|LSINIC` send `#01`, a single byte that in the SP0256 modes is
allophone 1, not a command at all.

### Since this snapshot

The table above is as of 2026-10-22 and four bytes have moved on (and since
2026-11-05, `#C3`, `#EB` and `#E8`-`#EA` have cases too -- the top of this file):

- `#C2` **is** a command here now. `|PCMTEST` was the one Mike missed from
  LambdaSpeak 3, so it got implemented rather than left unclaimed: it plays
  the greeting chime.
- `#C5` is claimed too, and it is ours alone -- LS3 does not send it from any
  of its 79 RSXs. One parameter byte, `0` off and anything else on, and it
  turns the two bus activity LEDs off. `|BUSLED,n` in our ROM; see
  [leds.md](leds.md).
- `#C3` and `#C6` are PlayCity's now: `#C3` plus one byte turns it off (`0`),
  on (`1`) or silences it (`2`), and `#C6` reads its state back as a getter.
  So LS3's `|SPEAKMODE` and `|DAISY` no longer fall through -- they collide.
  `|SPEAKMODE` sends `#C3` alone, so the next byte the CPC writes is taken as
  the PlayCity switch, and `|DAISY` gets a getter reply where it wanted a song.
  **Undone on 2026-11-05:** PlayCity and the LEDs moved behind `&D0`, and
  `#C3`, `#C5` and `#C6` are LambdaSpeak 3's again -- see the top of this file.

## Why this argues for our own ROM

Mike's suggestion, and the table was the argument for it. Before
2026-11-05, of 79 RSXs, 8 sent bytes we did not implement and 6 sent bytes we
implemented as something else -- 11 and 4 when this was written, before
`#C2`, `#C3` and `#C6` were claimed, and not counting `|HAL9000`, whose `#C7`
is the handshake here. Since 2026-11-05 only `#C7` means something else, and
`#C8`, `#01` and `#F2`-`#F4` are unclaimed. The
overlap is real -- `|SP`, `|SAYTIME`, the getters, the mode switches and the
settings all work, and were confirmed working on hardware -- but chasing the
remainder means debugging someone else's command surface against a card whose
map has deliberately moved on.

A ROM of our own would expose only what this card does, with the bytes it
actually uses, and could carry the getters as RSXs so nobody writes a sentinel
loop in BASIC again. That ROM exists: `rom/lsairom.asm`, built as
`roms/LSAI.ROM`, below.

## Every RSX, with its byte

The *ours* column is as of 2026-11-05, after LambdaSpeak 3's bytes came back.

| RSX | byte | ours |
| --- | --- | --- |
| `|WAIT` | parameters | -- |
| `|RESET` | `#FF` | RESET |
| `|LAMBDASPEAK` | parameters | -- |
| `|SP` | parameters | -- |
| `|STOP` | `#DF` | STOP |
| `|SETVOLUME` | parameters | -- |
| `|GETVOLUME` | `#CE` | (handled) |
| `|SETVOICE` | parameters | -- |
| `|GETVOICE` | `#CD` | (handled) |
| `|SETSPEED` | parameters | -- |
| `|GETSPEED` | `#CC` | (handled) |
| `|SETDELAY` | parameters | -- |
| `|GETDELAY` | `#CA` | (handled) |
| `|GETLANGUAGE` | `#CB` | (handled) |
| `|ENGLISH` | `#E7` | (handled) |
| `|SPANISH` | `#E6` | (handled) |
| `|SPEAKMODE` | `#C3` | (handled) |
| `|SSA1` | `#ED` | SSA1_EMU |
| `|LAMBDA` | `#EF` | (handled: Epson, `:-)n` only) |
| `|DECTALK` | `#EE` | DECTALK |
| `|DKTRONICS` | `#EC` | DK_EMU |
| `|GETMODE` | `#CF` | (handled) |
| `|BLOCKON` | `#EA` | accepted, ignored |
| `|BLOCKOFF` | `#EB` | accepted, ignored |
| `|CONFON` | `#E9` | (handled) |
| `|CONFOFF` | `#E8` | (handled) |
| `|GETSLOW` | `#E4` | (handled) |
| `|GETFAST` | `#E5` | (handled -- the clock's getters answered by the bus interrupt; see below the table) |
| `|GETVER` | `#C9` | (handled) |
| `|SPEAKINFO` | `#C8` | -- |
| `|HAL9000` | `#C7` | HANDSHAKE |
| `|DAISY` | `#C6` | accepted, not implemented |
| `|SPSCREEN` | parameters | -- |
| `|PCMTEST` | `#C2` | (handled) |
| `|PLAY` | parameters | -- |
| `|EPLAY` | parameters | -- |
| `|AMDRUM` | `#E3` | AMDRUM |
| `|LSHELP` | parameters | -- |
| `|LSINIT` | `#01` | -- |
| `|LSINIC` | `#01` | -- |
| `|SPFILE` | parameters | -- |
| `|SSASP0` | `#E2` | SSA1_SP0 |
| `|DKSP0` | `#E1` | DK_SP0 |
| `|XBLKON` | `#F3` | -- |
| `|XBLKOFF` | `#F4` | -- |
| `|SAYTIME` | `#DD` | (handled) |
| `|SAYDATE` | `#DC` | (handled) |
| `|EECLR` | `#F8` | (handled) |
| `|EETEST` | `#F5` | (handled) |
| `|PCMUP` | `#E8` | (handled) |
| `|PCMMODE` | parameters | -- |
| `|PCMPLAY` | parameters | -- |
| `|GETTIME` | parameters | -- |
| `|GETDATE` | parameters | -- |
| `|SETTIME` | `#E8` | (handled) |
| `|SETDATE` | `#E8` | (handled) |
| `|GETTEMP` | parameters | -- |
| `|MP3PLAY` | parameters | -- |
| `|MP3XPLAY` | parameters | -- |
| `|MP3PLAYC` | parameters | -- |
| `|MP3PLAYF` | parameters | -- |
| `|MP3VOL` | parameters | -- |
| `|MP3STOP` | parameters | -- |
| `|MP3HOLD` | parameters | -- |
| `|MP3CONT` | parameters | -- |
| `|MP3RES` | parameters | -- |
| `|MP3SLEEP` | parameters | -- |
| `|MP3WAKE` | parameters | -- |
| `|SERIAL` | `#F1` | SERIAL |
| `|SEROFF` | parameters | -- |
| `|GETFMODE` | `#F2` | -- |
| `|EEUP` | parameters | -- |
| `|EEGET` | `#F7` | (handled) |
| `|SAYTEMP` | `#D1` | (handled) |
| `|HIBERNATE` | `#E8` | (handled) |
| `|RESUME` | `#E8` | (handled) |
| `|LED` | `#F0` | LED |
| `|BIGWATCH` | `#F2` | -- |
| `|GETMED` | `#E0` | (handled) |

**`#E5`, the fast getters, and the clock (2026-11-17).** LambdaSpeak 3's
getters were timed -- `#E4` slow, `#E5`/`#E0` fast -- and FutureOS, which
switches the fast ones on at `|OS`, reads a clock getter with the very next
`IN`, 2-3 us after the `OUT`, then waits for status `&20` or `&80` (ROM A
`&DF30`, `&DF80`). The main loop is far too slow for that IN, so with the fast
getters on, a write of `#D2`-`#D9` to `&FBEE` is answered by the bus
interrupt: the value goes straight into the port's FIFO, with the status
behind it, and the main loop then leaves that getter alone. The value comes
from a copy of the clock refreshed every 100 ms in the background, a bus step
per main-loop pass -- the bit-banged I2C read used to take 3 ms inside the
loop and starved every read behind it, which was also `|BIGCLOCK`'s
occasional wrong digit. The slow getters, and LSAI's own (its ROM sends `#E4`
at init), are unchanged. See [`futureos.md`](futureos.md), gotcha 2.

## Our own ROM, and the one bug that blocked it

`rom/lsairom.asm` -> `roms/LSAI.ROM`, 75 RSXs today (73 when first tried). First tried on hardware
2026-10-22 evening: `|LSAIHELP`, `|LSINFO` and the mode switches worked;
`|SAY` spoke **every second call** and reset the card in between. Fixed by
2026-10-28 -- see *Fixed*, at the end. What follows is the record of the hunt.

Because the CPC executes out of this card's emulated ROM, a card reset takes
the CPC with it: it stops answering upper-ROM reads for a few hundred
milliseconds, so the Z80 fetches garbage mid-instruction. The screen garbage
Mike saw is the card rebooting, not a separate fault.

### What it is not

Three tests, each eliminating a suspect, none of which needed the CPC:

| test | result |
| --- | --- |
| console `'w'`, calling `ls4_speak_line()` six times over USB | all six spoke, uptime monotonic -- no reset |
| `emu/romtest.lua`, watching the bus in MAME | `\|SAY` writes `&EE`, `h e l l o`, `&0D` -- correct |
| a throwaway host harness (never committed) under ASan and UBSan, 40 rounds of that sequence | no memory error |

So it is not DECtalk, not the ROM, and not memory corruption in the protocol
layer. What is left is the part none of those three can reach: the card's own
bus machinery -- the write ISR, the PIO, or their interaction with core 1.

The distinguishing feature is **speed**. `DECTALK.BAS` has always worked, and
it dribbles bytes out of BASIC; the ROM writes `&EE` and five characters and a
carriage return in about thirty microseconds, from `out (c),e` in a loop. That
is the one thing the CPC does here that nothing else has.

### Name collisions, if both ROMs are armed

19 of our 75 names are also LS3.ROM's, and the CPC dispatches to whichever ROM
it finds first -- so with both armed, `|SSA1` may well run LS3's, which sends
`&ED` where ours sends `&E2`:

    |AMDRUM |DECTALK |LED |LSHELP |MP3STOP |MP3VOL |PCMPLAY |PCMTEST
    |PCMUP |RESET |SAYDATE |SAYTEMP |SAYTIME |SERIAL |SETDATE |SETTIME
    |SPSCREEN |SSA1 |STOP

Not a bug in either ROM, but worth knowing before concluding that one of them
is misbehaving.

### |SAY resets the CPC on the second call -- four wrong theories and where it actually points

Settled since -- see *Fixed*, below. This is the record of the hunt: what was
eliminated and the suspect it ended on, so none of it has to be rediscovered.

`|SAY` worked on the first call and reset the **CPC** on the second. The card
did not reset -- its uptime ran straight through at 382 seconds. What died was
the CPC, because it executes the RSX out of the card's emulated upper ROM
while the card is busy speaking: core 1 on DECtalk, thrashing the flash cache.
One mis-served instruction fetch sends the Z80 into nonsense, which is the
screen garbage.

Everything fits that and nothing else:

* `DECTALK.BAS` has always worked -- BASIC runs from RAM and fetches nothing
  from the card while it speaks
* driving `ls4_speak_line()` over USB: six calls, six utterances, no reset
* the bytes on the bus are correct in MAME, where the ROM is real silicon
* a host replay of the sequence is clean under ASan and UBSan
* the FIRST call always works, because the card is idle when the RSX is fetched

Three workarounds were tried, in Mike's own order of ideas, and each bought a
factor without fixing anything:

| attempt | result |
| --- | --- |
| pace the writes 0.8 ms apart, no polling | no change -- the contention is with speech, not the writes |
| poll the card's READY bit between bytes | **worse**: in DECtalk mode READY means "finished speaking", so it never came ready and simply read `&FBEE` 2000 times a byte |
| wait in the CPC's own firmware (`MC WAIT FLYBACK`) until idle | survives two calls, resets on the third |

The last one is the right shape -- the wait runs in the CPC's lower ROM, real
silicon, and the status poll is I/O rather than a ROM read -- but the loop
*around* it is still fetched from the card, five to seven instructions a frame
while it speaks. Fifty exposed fetches an utterance instead of hundreds of
thousands. A factor, not a fix.

Zero exposure needs the vector head's trick: a stub copied to RAM with the
upper ROM switched off, which an RSX ROM can only do by reserving RAM down to
a fixed address at init -- a cost paid by every program whether it speaks or
not.

The real fix is the one `docs/board.md` already names: get ROM serving off the
main loop, which also runs the audio mixer, the way `mattcallow/CPC_PICOROM`
does with a core that does nothing else. Until then, it seemed, anything
executing from this card's ROM while it speaks was on thin ice -- the vector
head included. The next section is why that theory was dropped.

#### The theory that looked right, and was not

The story was: the CPC executes the RSX out of the card's emulated upper ROM
while the card is busy speaking -- core 1 on DECtalk, thrashing the flash
cache -- and one mis-served instruction fetch sends the Z80 into nonsense.

It fitted everything until it was tested properly. `|SAYK` blocks in
`KM WAIT CHAR`, inside the CPC's own lower ROM: **no fetches from the card at
all** while it speaks. It still reset on the second call. And `|BIGCLOCK`
speaks with `&DD`/`&DC`/`&D1` and redraws the screen continuously from the
same ROM, for minutes, without trouble.

So fetch contention during speech is not the cause. Three workarounds were
built on that theory and each only moved the failure from the second call to
the third: pacing the writes 0.8 ms apart, polling the card's READY bit
(which made it worse -- in the DECtalk mode READY means "finished speaking",
so it never came ready and read `&FBEE` two thousand times a byte), and
waiting on frame flyback.

#### Eliminated, with the test that did it

| ruled out | by |
| --- | --- |
| DECtalk itself | console `'w'`, six utterances over USB, uptime monotonic |
| the bytes the ROM sends | MAME stub: four consecutive `\|SAY`s, including one from a string variable, all exact |
| `sendstr` / string descriptors | the same -- it is correct, repeatedly |
| memory corruption in the protocol layer | 40 rounds of `&EE` + text + CR under ASan and UBSan |
| the card resetting | its uptime runs straight through; the CPC dies, the card does not |
| fetch contention during speech | `\|SAYK`, zero fetches, still crashes |
| speech from a card-served ROM as such | `\|BIGCLOCK` speaks and draws from the ROM indefinitely |
| the RSX path in general | `\|VOLUME` and `\|STOP` repeat happily |

#### What is left

Everything that fails goes through the card's **text collector**; nothing that
works does.

`|BIGCLOCK` speaks with a single byte and the card composes the sentence
itself. `|SAY` sends `&EE`, the text, and a carriage return -- so the collector
runs, and it runs **in the write ISR**, while `ls4_proto_tick()` in the main
loop can call `speak_buffered()` on the flush timer. Two contexts touching
`text_buf` and `text_len` with nothing between them.

That would explain the rest of it:

* `DECTALK.BAS` is safe because BASIC dribbles bytes out slowly, so the flush
  timer and the ISR rarely meet in the middle of a line
* driving `ls4_speak_line()` over USB is safe because no collector is involved
* the host ASan run proves nothing either way: single-threaded, no ISR, so a
  race between the two is invisible there

The fix, the write-up said, belonged in `ls4_proto.c` -- either guard the
collector, or let the ISR only set a flag and have the main loop do the
speaking, which is what the rules already do for `&E9`. That is where the hunt
stood on 2026-10-22.

#### Fixed

By 2026-10-28 `|SAY` spoke on every call, and `|SAYK`, the diagnostic, was
removed that day. The ROM's half is `r_say` in `rom/lsairom.asm`: the carriage
return -- the byte that makes the card build the line and hand it to core 1 --
is written last and followed straight by the `RET`, so exactly one fetch from
the card falls in that window, and execution is then back in BASIC, in RAM.
The last suspect above did not hold up either: `ls4_proto_write()` is called
from `cpc_bus_poll()` in the main loop, not from the write ISR, so the
collector and the flush timer were never in two contexts.
