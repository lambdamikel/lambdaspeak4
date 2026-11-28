# Done for this year: a sampler, a screen reader, and a CPC that reflashes its own ROM board

*Posted 2026-10-29 and kept as written. Since then: eight ROM slots, 76 RSXs,
disc emulation with 54 flash discs, PlayCity, the LambdaSpeak 4 extras behind
`&D0` (`&E9` is now `&D0 &41`), and a 664/6128 build. The rev 3 boards
arrived from JLCPCB on 2026-11-12; the first was built, tested and released as
version 1.0 on 2026-11-27.*

**Video:** [LambdaSpeak AI — the final RetroChallenge entry](https://youtu.be/47bMKX4lLx4)

**Project page, with all the logs:** [hackaday.io/project/206813](https://hackaday.io/project/206813-lambdaspeak-4-aka-lambdaspeak-ai)

The last stretch turned the card into something I hadn't planned at the start. It was a speech and sound card; it ended up a sampler the CPC can load and play from BASIC, and — the one I'm happiest about — a way to give speech to software that was never written for it.

## It brings its own ROMs

Worth saying plainly, because it changes what the card *is*: **you don't need a disc drive, or a tape, to do anything fun with it.**

The card holds four 16 KB expansion ROMs in its own flash and serves them to the CPC over the bus. Two of those slots are already full of things worth having — the LambdaSpeak AI ROM with its 57 RSX commands, and the vector head. Plug the card into a bare 464, switch on, and you have speech, the voice modes, the clock, the drum modes, the sampler, MIDI, MP3 and an animated talking head, all from ROM, typed straight into BASIC. Nothing to load.

And the slots are rewritable from the CPC itself with `|ROMUP`, so the ROM set isn't fixed either.

## `|SPSCREEN` — speech for programs that can't speak

The card reads the CPC's text screen aloud. `|SPSCREEN` takes the whole thing, or `|SPSCREEN,x1,y1,x2,y2` a window, in the coordinates `LOCATE` already uses.

The point is retrofitting. You don't patch a program's text output, you don't need its source, you don't need it to know the card exists. Let it print as it always did, then read the part that matters — one added line. It reads with `TXT RD CHAR`, so it sees what's genuinely *on* the screen, including anything the firmware or another ROM drew. Trailing spaces go, and a row of nothing but spaces ends the utterance instead of being spoken, so a blank line becomes a pause and the phrasing comes out right for free. `|STOP` cuts it off mid-sentence.

Works in MODE 0, 1 and 2 — it takes the width from the current mode.

## The vector head

The most fun thing on the card isn't on the card at all — it's [a project in its own right](https://github.com/lambdamikel/animated-speaking-cpc-vector-head). A 1985 hand-digitised wireframe head, redrawn in Z80, animated in real time: type a sentence and the lips, jaw, chin and eyes move **on the allophones**, not on a timer.

That lip-sync is why `&E9` exists on this card. The CPC sends text, the card runs it through its letter-to-sound rules and hands the allophone stream *back*, so the head knows what it's about to say before it says it. Getting that stream out through `&FBEE` fast enough was one of the harder bits of the whole month — the head reads it in tight machine code, far quicker than the card's main loop comes round, so it ends up DMA-fed straight from the PIO's FIFO.

New this time: it runs from one of the card's own ROM slots instead of a disc, with its own LambdaSpeak AI greeting. There's an Apple II version too, speaking through [Perfect Paul ][](https://github.com/lambdamikel/perfect-paul-ii).

## Also new

- **Its own expansion ROM.** 57 RSX commands, written fresh rather than ported. Last time I said we were starting on this; it's done.
- **`|PIANO`** — a polyphonic PCM keyboard on the CPC's own keys. 38 keys across both letter rows in a tracker layout, C4 to G#6, cursor keys transposing by octaves and semitones, eight voices sustaining independently. The piano sample is synthesised rather than recorded, so it ships with the project.
- **`|PCMUP` / `|PCMDEF`** — upload a sample from BASIC into the card's flash, say what rate and pitch it was recorded at, and note mode resamples it per key. It survives a power cycle. The Ghostbusters clip came off the 1990s LambdaSpeak sample disc.
- **`|ROMUP`** — the CPC reflashes the card's own expansion ROM slots from BASIC. Four 16 KB slots, no programmer, no EPROM eraser. The new ROM is live before you even reset.
- **A demo disc**, 28 BASIC programs, one for every feature — for when you *do* have a drive.

## How this was built

**Claude Code did the work** — firmware, the bus protocol, the PIO, the expansion ROM in Z80, the host tools, the demo programs, the documentation. Not assistance with my code; it wrote essentially all of it, diagnosed most of its own bugs, and wrote its own tests and host harnesses to do it.

My part was testing on real hardware, steering, and being a deliberately critical tester — and proposing the fun features. `|PIANO` extending across the whole keyboard, the screen reader, the clock in my own 1987 digits: those came from me asking "can it also do this?" The best catches of the week were me listening and saying "that doesn't sound right" — the Ghostbusters sample was playing an octave too high, and that one observation beat all the reasoning that had put it there.

And here's what I really want to say about it. Look at the span of this thing: a PIO-based CPC bus interface answering inside a Z80 cycle, SP0256-AL2 emulation, DECtalk on the second core, four-slot ROM emulation, an eight-voice sampler, Amdrum, serial and MIDI, a DS3231, a 57-command Z80 expansion ROM, and a disc of demos — plus the schematic and PCB. **A single experienced CPC hardware-and-software developer would have been at this for a year, and I think that's generous. We did it in a month.** That's what the collaboration bought: not shortcuts, but a rate of progress that made a month's deadline the right size for a project this wide.

## What didn't get done

- **No disc emulation.** The card already answers the expansion bus and serves ROM images out of its own flash, so it's the natural next step, but presenting a disk image is the FDC protocol rather than a read of a byte. A much bigger job.
- **No PlayCity.** Two more AY chips and a CTC for six extra sound channels. Audited, not built.
- **One more PCB revision before release.** Board one (a rev 2 PCB) needs a Schottky on `ROMDIS` — `U5` is push-pull and holds the shared line low for as long as the card is powered, so no other ROM card in the machine can ever assert it. A DDI-3 running Parados lost its ROM entirely until I bodged it. That plus a pull-up on the level shifter's `DIR` and some silkscreen work, and the board is releasable. That is rev 3, routed and sent to JLCPCB on 2026-11-06.

RetroChallenge was great fun to take part in — a deadline is exactly what a project like this needs. Thanks to everyone who followed along, and see you next year!
