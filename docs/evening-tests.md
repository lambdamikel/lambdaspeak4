# Test list, 2026-10-21

These lists were run on the rev 2 prototype, board 1, which the firmware was
developed on. The first rev 3 card passed the regression pass below on
2026-11-27 ([`bring-up.md`](bring-up.md)). The slot numbers are board 1's
flash disc library.

Everything below is new or untouched-on-hardware as of this evening. It is
ordered so that a failure early tells you something about everything later —
run it in order, and stop at round 0 if that fails.

Flash `firmware/build/lambdaspeak4.uf2` first. `tools/flash.sh`
does it: a 1200-baud touch, no picotool needed (README, *Building and flashing*).

## Round 0 — two minutes, nothing connected

| | | expect |
|---|---|---|
| 1 | console `s` | **`funcsel 11`** on GP30 and GP31 |
| 2 | console `h` | the three-read handshake, all four modes |
| 3 | console `d` | read SMs alive, `status now` sane |

**`s` is the gate.** `uart0`/`UART_AUX` was fixed today and six programs hang
off it. If it reports 2, nothing serial will work and nothing in rounds 2 or 3
is worth starting — say so and skip to round 4.

**`h` is the regression that matters most.** Today's per-port status change
rewrote the refill that the SSA-1 handshake depends on. `h` replays Roland in
Space's three reads without the CPC, so it catches a break before a game does.

## Round 1 — the emulation modes (no extra hardware)

| | | expect |
|---|---|---|
| 4 | `EMU.BAS` | HELLO four times: two voices |
| 5 | `SSA1_DEMO.DSK` | still detects and speaks |
| 6 | Roland in Space | still speaks, in `&E2` |
| 7 | `&ED` from BASIC, then Roland | speaks in DECtalk's voice |

`&ED`/`&EC` have never run on hardware and nothing on the disc selected them
until today. Idle status is `&BF`/`&3F` in the SP0 modes — unused bits float
high on the real part — and `&80`/`&40` in the emulation modes. (As of that
evening. Since the Roland in Space fix all four carry the floating bits and
idle alike: `&BF` in the SSA-1 modes, `&7F` in the DK'tronics ones --
`ls4_proto_status_at()`.) **The pause
before `&ED` speaks is correct**: a write only marks the stream dirty and it is
spoken once the CPC stops writing.

5 and 6 are regressions, not features. They passed before today.

## Round 2 — MIDI (needs the S2, or any MIDI device)

A Waveblaster needs no firmware: wire pin 4 to **GP30**, +5 V and ground. That
pin already feeds `J7` pin 5 through `R15` as well, so the DIN socket and an S2
on Dupont leads see the same bytes.

| | | expect |
|---|---|---|
| 8 | `MIDIU.BAS` | keys 1-8 play; incoming bytes print |
| 9 | `MIDI.BAS` | **must not hang at line 50** |
| 10 | `ALFEA.BAS` | the ALF theme |
| 11 | RESET, then `ALFSER.BAS` | the same song, other mode |
| 12 | `MIDIIN.BAS` | prints what arrives |

**9 is the READY-byte fix.** `WAIT &FBEE,16` is what every LambdaSpeak 3 MIDI
demo does and this card answered 32 until today. A hang there means it is
still wrong.

8 and 12 are MIDI **IN**, which has never run at all — it is what the per-port
status was for.

The RESET before 11 was not optional then: nothing escaped `&EA` but the button. MIDI mode leaves on `&FF 20` now (`|MIDIOFF`), and is `&D0 &42 0` since 2026-11-05.

## Round 3 — MP3 (needs the module and a card)

| | | expect |
|---|---|---|
| 13 | console `S` | track 1 plays, no CPC involved |
| 14 | `MP3.BAS` | 1-9 tracks, `z`/`x`/`m`, SPACE |
| 15 | `MP3ASK.BAS` | **nothing** — see below |

If `s` said 11 and `S` is silent, it is the module or the card, not the
firmware. `MP3ASK.BAS` is there to tell those apart, and it is expected to
report 0 bytes: this module obeys everything and transmits nothing.

## Round 4 — LambdaDrum

| | | expect |
|---|---|---|
| 16 | `DRUMCHK.BAS`, page 1 | `7F 85 8B` if the built-in kit is there |
| 17 | `DRUMUP.BAS` | PASS, about a minute |
| 18 | `DRUMMER.BAS` | 12 pads |
| 19 | `DRUM8.BAS` | eight voices, note mode |
| 20 | `SEQ.BAS` | 16 steps, 11 tracks + an SP0256 track |

**Run 16 first.** All three players are silent on an empty store, and that
silence looks exactly like a broken engine, mixer or bus.

17 is the `&FE`/`&F9` wire format, which step 5 deliberately left untested. It
is non-destructive — page 255, saved and restored — so it cannot cost a loaded
kit.

## Round 5 — the ROM, and `&E9` (now `&D0 &41`)

| | | expect |
|---|---|---|
| 21 | `VHLSAI.ROM` in a slot (from the vector head repo -- `roms/README.md`), `|VH` | the head speaks typed text |
| 22 | `&D0 &40 0`, text, CR from BASIC (`&E8` until 2026-11-05) | `|SPO` |

`&E9` has never run on real hardware. It passes in MAME against a stub card
(`tools/run_lsai.sh` in the vector head repo), so the ROM side is proved and
the card side is not. (Written for that round. It passed on the card on
2026-11-05, as `&D0 &41` -- test 25.)

## Round 6 — after LambdaSpeak 3's bytes came back (2026-11-05)

`878571b` moved `|SPO`, `|PHON`, `|MIDI`, PlayCity and `|BUSLED` behind `&D0`
and gave `&E8`-`&EB`, `&C3`, `&C5`, `&C6` back to LambdaSpeak 3; `e556633` put
the voices in LambdaSpeak 3's order. All pass on the host and in MAME; these
are the ones only the card can show. BASIC 1.0: strings go to an RSX as `@a$`.

**All of round 6 passed on the 464 on 2026-11-05**, card firmware c61e6ee,
LSAI.ROM 00214603 -- and Tab Composer 2.0 through `|MIDI`.

| | | expect |
|---|---|---|
| 23 | `a$="HELLO":\|SPO,@a$` | the SP0256 says it -- passed 2026-11-05 |
| 24 | `a$="HELLO":b$=SPACE$(20):\|PHON,@a$,@b$:PRINT LEN(b$);:FOR i=1 TO LEN(b$):PRINT ASC(MID$(b$,i,1));:NEXT`, in `\|SSA1`, `\|DECTALK`, then `\|DK`; and `\|PHON,@a$` | `5 27 7 45 53 4` for HELLO; in DK mode "The card is not answering ... In DK mode? \|SSA1 first." and LEN 0; the one-parameter form prints `5 allophones: 27 7 45 53 4`. Before the ROM read them itself, DK mode gave 120: the floating bus -- passed 2026-11-05 |
| 25 | `\|SSA1`, `\|VH`, type a sentence | the head says what was typed -- the `&D0 &41` exchange on real hardware -- passed 2026-11-05 |
| 26 | `\|PLAYCITY,1`, `\|PCINFO`; flash disc 27 `RUN"RST10`; `\|PCOFF`; `\|PLAYCITY,0`, `\|PCINFO` | on; music; silence; off -- passed 2026-11-05 |
| 27 | `\|BUSLED,0`, then `FOR i=1 TO 3000:x=INP(&FBEE):NEXT`; `\|BUSLED,1`, the same; then `CAT` | dark, then flickering; `CAT` flickers them either way -- that is the drive light, which `\|BUSLED` deliberately leaves alone. (First written as `CAT` alone, which tested the drive light) -- passed 2026-11-05 |
| 28 | `\|DECTALK`, then `\|VOICE,n` and `a$="voice test":\|SAY,@a$` for n = 1 to 9 | Paul, Harry, Betty, Ursula, Dennis, Kit, Frank, Rita, Wendy -- passed 2026-11-05 |
| 29 | in DECtalk mode: `OUT &FBEE,&C3`; `OUT &FBEE,&E8:OUT &FBEE,&C3`; `OUT &FBEE,&E9`; `OUT &FBEE,&EA`, `\|MODE` | "DecTalk mode."; silence; -; still DECtalk, not MIDI -- passed 2026-11-05 |
| 30 | MIDI device on J7: `\|MIDIPIANO`; flash disc 29 `RUN"ALFEA`, `RUN"MIDIU`, `RUN"ALFSER`; then `\|MIDIOFF`, `\|FLASHDISCS` | notes; the song, keys 1-8, the song again -- ALFSER no longer asks for the RESET button; the list -- passed 2026-11-05 |
| 31 | after `\|MIDI` (or TRACKER), reset the CPC; `\|FLASHDISCS`; `\|MIDIOFF`; `\|FLASHDISCS` | "not answering ... In MIDI mode? \|MIDIOFF first."; then the list -- a CPC reset keeps MIDI mode since c61e6ee -- passed 2026-11-05 |

## What I would expect to break, in order

1. the UART funcsel — two lines, changed today, nothing downstream works without it
2. `&EA` MIDI IN — never run, and the per-port status is new
3. `&ED`/`&EC` — never run on hardware
4. the `&FE` upload from the CPC — never run
5. `&E9` on the card — never run

(Written for that round. Since then 1 has passed -- every serial and MIDI
test since runs on it -- and 2 with `MIDIIN.BAS`, again on 2026-11-06; 3
with Roland in Space and World Pool, and 5 -- now `&D0 &41` -- with `|PHON`
and the vector head on 2026-11-05; MIDI mode is `&D0 &42` since that day.)

Everything in round 0 and tests 5, 6, 18, 19, 20 are regressions: they worked
before today and today's refill rewrite is the thing that could have cost them.

# Regression pass, 2026-11-04

The whole card on the 464, after the flash disc library, |FLASHDISCS paging
and the new greeting. Every test passed in the end; what each one needed is
written down because most of the failures on the way were the test's, not the
card's. The disc numbers are the flash slots as they stood that night, on
this bench's card: the games and speech discs are not shipped here, and
ReSeT #10 (`RST10`, here and in test 26 above) needs 128K -- a RAM expansion
on a 464 ([`playcity.md`](playcity.md)).

| | test | how | notes |
|---|---|---|---|
| 1 | SSA-1 demo | `\|SSA1`, flash disc 22 | |
| 2 | Roland in Space, SSA-1 | `\|SSA1`, `\|LOADFLASHDISC,19`, `RUN"DISC` | three CPC power cycles in a row; the check it makes is a 30 us race -- see `docs/board.md` |
| 3 | DK'tronics | `\|DK`; 21 `RUN"DISC`, 23 `RUN"JUMPJET` | |
| 4 | DK'tronics speech software | 28, `RUN"SPEECH` | **BASIC 1.0 only**, and answer 30000: 39000 runs into AMSDOS's workspace. It speaks text printed between backticks |
| 5 | Amdrum | `\|AMDRUM`, 24 `RUN"DISC`, kits on 25 | |
| 6 | PlayCity | 26 `RUN"ARKOS`, 27 `RUN"RST10` | |
| 7 | the demo disc | 29: RTC, PIANO, PCSPO, PCDTALK, ECHO, SEQ, ROMUP | on **BASIC 1.0** -- see `disk/README.md`. SEQ needs the DR-660 kit (the loader's *Drum kit* tab, CPC off) |
| 8 | the MIDI tracker | 4, `\|MIDI` first, `RUN"TRACKER`, `!` to play | MIDI out, no SP0256 noise and no chime -- broke on 2026-11-05 when `&F8FF` left MIDI mode, because `RUN"` writes `&F8FF` too; fixed by not leaving it (c61e6ee) -- passed on the 464 the same evening. `\|MIDIOFF` afterwards |
| 9 | `\|ERASEFLASHDISC` | N, then Y | the erase runs once the CPC is quiet, so the slot goes a moment later |
| 10 | Parados as the disc ROM | the loader's ROM tab, CPC off | |
| 11 | `\|BIGCLOCK` | leave it, then SPACE | the hour drawn as a block of arrows was a bus bug, fixed |
| 12 | Alex Higgins' World Pool | SSA-1 (the power-up mode), 30 `RUN"DISC`, then SHIFT+S in the game | added 2026-11-05, passed: full speech. S is limited speech, CTRL+S none |
| 12b | the same, and Roland in Space, in DK'tronics mode | `\|SSA1`, `\|LOADFLASHDISC,30` (or 21), `\|DK`, `RUN"DISC` | added 2026-11-05. Failed first -- "no synthesiser": the disc controller still held &FBFE's responder when the probe read it -- and passed after the hand-back moved into the interrupt. `\|LOADFLASHDISC` must come before `\|DK`: in DK mode nothing that reads a reply works. World Pool passed again, SSA-1 and DK, on b2b12a6 |
| 13 | `\|MIDIOFF` | `\|MIDISER` or `\|MIDI`, `\|MIDIOFF`, `\|FLASHDISCS` | added 2026-11-05, passed: the list, not "not answering". From a speech mode it said "ay"; silent since the card drops a 20 straight after `&FF` -- to hear on the 464 |
| 13b | the way back from DK mode | `\|DK`, `\|FLASHDISCS`, then `\|SSA1`, `\|FLASHDISCS` | added 2026-11-05: the first prints "The card is not answering." with `In MIDI mode? \|MIDIOFF first.` and `In DK mode? \|SSA1 first.`; the second, the list. Passed on the 464 |
| 14 | *The Wrath of the MCPC*, LambdaSpeak version | flash disc 5, `RUN"WRATH-LS` | added 2026-11-05: it opens with `&FF &E8 &EF` -- LambdaSpeak 3's confirmations off, then Epson -- and spoke its English as SP0256 allophones, because `&E8` was `\|SPO` here. Expect DECtalk's voice -- passed the same evening, and with the right voices once they were in LambdaSpeak 3's order (e556633). The voices: the MCPC is Harry (`&B2`), Bit is Ursula (`&B4`), Tron is Paul (`&B1`), and no line says "colon" or a digit -- the `:-)n` icons are obeyed, not read. Also `\|SPO`, `\|MIDI`, `\|PLAYCITY`, `\|BUSLED`, which moved behind `&D0` |

For a fault that only shows after a disc load, arm the speech-port trace at
the right moment: load the disc, `c` on the console, then `RUN`, then `d`.

## The 6128, 2026-11-06 — the 664/6128 build

Board 1 (the rev 2 prototype) in a 6128, built with `-DCPC_664_6128=ON`, no disc ROM on the card,
discs from a Gotek on the machine's own controller. All passed:

| | test | |
|---|---|---|
| 1 | Star Wars from the 6128's drive, the card on the bus | the built-in controller is the only one answering |
| 2 | `SAVE` and `LOAD` on a real disc | |
| 3 | CP/M Plus, system disc 1 | boots, 61K TPA: the 128K bank switching with the card on the bus |
| 4 | `\|VH`, `\|FLASHDISCS` | the head speaks; "No flash discs in this firmware" |
| 5 | Roland in Space in `\|SSA1` and in `\|DK` | |
| 6 | the Arkos PlayCity player | |
| 7 | `\|BIGCLOCK` | time, date, temperature, spoken |
| 8 | `\|MIDIPIANO`, TRACKER (`\|MIDI` first) | |
| 9 | LambdaDrum (`\|PIANO`), `SEQ`, Amdrum | |

Parados as ROM 7 on the card does **not** work there: the 6128's AMSDOS
answers 7 whatever ROMDIS says, so the build never answers it (8cbac39).
