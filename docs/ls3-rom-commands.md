# What LS3.ROM actually sends
TFM's LambdaSpeak III driver ROM offers **79 RSX commands**. Every one is a
thin wrapper that writes a command byte to `&FBEE` -- `|SAYTIME` is literally
`ld a,#DD : jp #C48B`, and `#C48B` is `ld bc,#FBEE : out (c),a : ret`. So the
whole command surface decodes statically out of the jump block, without a CPC
and without guessing.

Taken from `LambdaSpeak3/cpc/tfm/LS3.ROM`, 2026-10-22, with the vector head
repo's `tools/dz80.py`. Our side is every `LS4_CB_*` in `ls4_proto.h` plus
every literal `case 0x..:` in `ls4_proto.c`: 56 bytes in all.

## The &E8-&EF block, where we diverge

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

## Why this argues for our own ROM

Mike's suggestion, and the table is the argument for it. Of 79 RSXs, 11 send
bytes we do not implement and 4 send bytes we implement as something else. The
overlap is real -- `|SP`, `|SAYTIME`, the getters, the mode switches and the
settings all work, and were confirmed working on hardware -- but chasing the
remainder means debugging someone else's command surface against a card whose
map has deliberately moved on.

A ROM of our own would expose only what this card does, with the bytes it
actually uses, and could carry the getters as RSXs so nobody writes a sentinel
loop in BASIC again. `roms/LSAI.ROM` is already a slot in the loader waiting
for it.

## Every RSX, with its byte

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
| `|SPEAKMODE` | `#C3` | -- |
| `|SSA1` | `#ED` | SSA1_EMU |
| `|LAMBDA` | `#EF` | EPSON |
| `|DECTALK` | `#EE` | DECTALK |
| `|DKTRONICS` | `#EC` | DK_EMU |
| `|GETMODE` | `#CF` | (handled) |
| `|BLOCKON` | `#EA` | MIDI |
| `|BLOCKOFF` | `#EB` | -- |
| `|CONFON` | `#E9` | GETSPO |
| `|CONFOFF` | `#E8` | SAYSPO |
| `|GETSLOW` | `#E4` | (handled) |
| `|GETFAST` | `#E5` | (handled) |
| `|GETVER` | `#C9` | (handled) |
| `|SPEAKINFO` | `#C8` | -- |
| `|HAL9000` | `#C7` | HANDSHAKE |
| `|DAISY` | `#C6` | -- |
| `|SPSCREEN` | parameters | -- |
| `|PCMTEST` | `#C2` | -- |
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
| `|PCMUP` | `#E8` | SAYSPO |
| `|PCMMODE` | parameters | -- |
| `|PCMPLAY` | parameters | -- |
| `|GETTIME` | parameters | -- |
| `|GETDATE` | parameters | -- |
| `|SETTIME` | `#E8` | SAYSPO |
| `|SETDATE` | `#E8` | SAYSPO |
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
| `|HIBERNATE` | `#E8` | SAYSPO |
| `|RESUME` | `#E8` | SAYSPO |
| `|LED` | `#F0` | LED |
| `|BIGWATCH` | `#F2` | -- |
| `|GETMED` | `#E0` | (handled) |

## Our own ROM, and the one bug blocking it

`rom/lsairom.asm` -> `roms/LSAI.ROM`, 52 RSXs. First tried on hardware
2026-10-22 evening: `|LSAIHELP`, `|LSINFO` and the mode switches work;
`|SAY` speaks **every second call** and resets the card in between.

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
| `host/saytest` under ASan and UBSan, 40 rounds of that sequence | no memory error |

So it is not DECtalk, not the ROM, and not memory corruption in the protocol
layer. What is left is the part none of those three can reach: the card's own
bus machinery -- the write ISR, the PIO, or their interaction with core 1.

The distinguishing feature is **speed**. `DECTALK.BAS` has always worked, and
it dribbles bytes out of BASIC; the ROM writes `&EE` and five characters and a
carriage return in about thirty microseconds, from `out (c),e` in a loop. That
is the one thing the CPC does here that nothing else has.

### Name collisions, if both ROMs are armed

19 of our 52 names are also LS3.ROM's, and the CPC dispatches to whichever ROM
it finds first -- so with both armed, `|SSA1` may well run LS3's, which sends
`&ED` where ours sends `&E2`:

    |AMDRUM |DECTALK |DKTRONICS |LED |LSHELP |MP3STOP |MP3VOL |PCMPLAY
    |PCMTEST |PCMUP |RESET |SAYDATE |SAYTEMP |SAYTIME |SERIAL |SETDATE
    |SETTIME |SSA1 |STOP

Not a bug in either ROM, but worth knowing before concluding that one of them
is misbehaving.
