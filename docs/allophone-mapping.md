# SP0256-AL2 allophones in the DECtalk voice

The `&ED` and `&EC` modes take an SSA-1 or DK'tronics allophone stream and
speak it with DECtalk instead of the SP0256. LambdaSpeak 3 did this with a
64-entry lookup table in `init_allophones()`; this is a rework of that table
and, more importantly, of the code around it.

Everything below was checked against the DECtalk core itself — the phoneme
table it actually parses (`usa_arpa[]`), and rendered audio from a native
build used as an oracle — rather than against the published phoneme list.

## What the syntax actually is

* Phonemes must be **lower or upper case ARPAbet inside square brackets**,
  preceded by `[:phone arpa speak on]`. Without that prefix the text is
  spelled out letter by letter.
* A duration is attached as `<ms>` directly after a phoneme, with no space.
  `<ms,pitch>` also works but forces the pitch, flattening intonation, so
  the duration-only form is what the converter emits.
* Durations are honoured linearly and almost exactly. Consonants and pauses
  come out within a few ms of what is asked for; vowels carry about **66 ms**
  of extra onset glide on top, measured across the whole vowel inventory.
* A **space is a word boundary**, not a pause. The silence phoneme is `_`,
  and only `_<ms>` gives a controlled gap.

## Traps in DECtalk's phoneme set

DECtalk never reports an unknown phoneme. It falls back to a one-character
match and speaks whatever that yields, so a wrong symbol is silently wrong.
Two of these caught LambdaSpeak 3 (`ehr`, `awt`); `ng` is the obvious fix for
its `n`, and is wrong too:

| written | what DECtalk does | what was meant |
|---|---|---|
| `ng` | parses as `n` + `g` | `nx`, the velar nasal |
| `ehr` | an alias for `er` (the vowel of *bear*) | `ir`, the vowel of *clear* |
| `awt` | `aw` followed by a real `/t/` | `aw` |

Also worth knowing: `rr` is the **syllabic vowel** of *bird* (412 ms by
default), not the consonant `/r/` (71 ms), and `axr` is simply an alias for
it. Bare `l` only resolves through a compatibility hack for old DECtalk
songs; `ll` is the proper symbol and is what the table uses.

## The table fixes

Twelve of the 64 entries changed:

| code | allophone | was | now | why |
|---|---|---|---|---|
| 0x20 | AW *Out* | `awt` | `aw` | the *t* of the example word is not part of the allophone |
| 0x27 | RR2 *Brain* | `rr` | `r` | RR1 and RR2 are both consonantal `/r/`; `rr` added a syllable |
| 0x2C | NG *Anchor* | `n` | `nx` | the velar nasal was being lost |
| 0x2F | XR *Repair* | `ar` | `er` | XR is `/air/`, not `/ar/` |
| 0x33 | ER1 *Letter* | `er` | `rr` | unstressed `/er/`, not the vowel of *bear* |
| 0x34 | ER2 *Fir* | `er` | `rr` | stressed `/er/`, same correction |
| 0x3C | YR *Clear* | `ehr` | `ir` | `ehr` is `er`, so *clear* rhymed with *care* |
| 0x00–0x04 | PA1–PA5 | `_` | `_` + duration | see below |

The audible result, as the A/B rendering shows: *clear* stopped rhyming with
*care*, *fir* stopped being *fair*, *singing* stopped being *sinnin'*,
*brain* stopped being *buh-urr-ain*, *computer* stopped ending in *-air*,
and *out* lost its doubled `/t/`.

ER1 and ER2 now map to the same symbol, as do several other pairs. That is
correct: in the SP0256 they are the same sound at different lengths, and the
length is now carried.

## The bigger fixes were not in the table

Two things in `speak_buffer()` mattered more than any single symbol.

**Every allophone was followed by a space.** Since a space is a word
boundary, each allophone became its own word. That suppressed coarticulation
across the entire utterance and stretched it by about a fifth — *hello
computer* ran 1120 ms as separate words against 921 ms joined. The converter
was changed to emit phonemes with no separator, and on 2026-10-21 changed
back: concatenation is ambiguous to DECtalk's phoneme parser and does not
fail safely — given ROLAND as `rowllaend` it speaks "err" and drops the rest
of the word. A stretched word is cosmetic; a truncated one is wrong. Every
phoneme is again followed by a space, as on LambdaSpeak 3
(`sp0256/src/allophone_map.c`).

**All five pause codes rendered identically.** PA1 through PA5 were mapped to
`_` in the table but emitted as a bare space, and the line that would have
given them their durations was commented out. PA1 (6.4 ms) and PA5 (198.4 ms)
therefore sounded exactly the same — measured at 676.2 ms for the same test
phrase in all five cases. With the durations restored they came out at 682.6,
721.3 and 875.8 ms for PA1, PA3 and PA5 (measured on 2026-09-24, with the
phonemes joined), which is the rhythm the stream's author wrote.

Pauses of 90 ms and over (PA4, PA5) also get a word boundary, since those are
the ones SP0256 programs use between words; the shorter ones are stop
closures inside a word and stay inline.

## Validating the whole table against the core

DECtalk can be made to report the phonemes its own letter-to-sound rules
produce:

```
[:log phoneme on]anchor letter fir brain clear repair store alarm whig
```

which writes them to `log.txt` and to stderr. Running every one of the
datasheet's example words through it checks the table against the
synthesiser's own pronunciation rather than against anybody's reading of the
phoneme chart. All 64 entries now agree with it:

| word | DECtalk's own phonemes | confirms |
|---|---|---|
| anchor | `ae nx k rr` | NG → `nx`, ER1 → `rr` |
| letter | `ll eh t rr` | ER1 → `rr`, LL → `ll` |
| fir | `f rr` | ER2 → `rr` |
| brain | `b r ey n` | RR2 → `r`, not `rr` |
| whig | `w ih g` | WH → `w`, with no aspiration |
| clear | `k ll iy r` | YR → `ir` |
| repair | `r ix p ey r` | XR → `er` |
| store | `s t ow r` | OR → `or` |
| alarm | `ax ll aa r m` | AR → `ar` |

The last four need a note. DECtalk's front end never emits the r-coloured
symbols `ir er ar or ur` at all — it spells every one of them as a plain
vowel followed by `r`. They are not different sounds, though: `ir` renders
**bit-identically** to `iy`+`r`, `er` to `ey`+`r`, `ar` to `aa`+`r` and `or`
to `ow`+`r`. The single symbol is used here because a single `<ms>` then
covers the whole r-coloured vowel, which is what the SP0256 has — spelling it
as two phonemes would attach the duration to the `r` alone.

One entry deliberately disagrees with its example word. DECtalk says *bath*
with a voiceless `th`, but DH1 and DH2 are a positional pair in the SP0256's
own naming, like KK1/KK2/KK3 and NN1/NN2, so both are the voiced sound; the
voiceless one is TH at 0x1D. The datasheet printings that give DH2's example
as *bathe* are the self-consistent ones.

## Timing modes

`ls4_proto_set_allo_timing()` selects how much of the SP0256's own timing to
impose (the console's `v` cycles it):

| mode | effect |
|---|---|
| `NONE` | LambdaSpeak 3 byte for byte: every pause is a bare space, DECtalk chooses every duration |
| `PAUSES` | pauses keep their lengths, phonemes run free |
| `FULL` | every allophone held to its datasheet length — **the default** |

`FULL` is the default because DECtalk's own durations run fast. On *Roland in
Space*'s fifteen allophones `NONE` takes 0.98 s, `FULL` 1.79 s, and the chip's
own lengths sum to 1.67 s (`sp0256/src/ls4_proto.c`). LambdaSpeak 3 got away
without durations because its DECtalk is the Epson S1V30120, whose defaults
sit closer to the SP0256's.

In `FULL`, the 66 ms vowel onset is subtracted where there is room for it, so
long vowels land near their true length instead of running over.

Every allophone line is also prefixed with `[:dv pr 0]`, which zeroes the
pitch range. Without it DECtalk applies sentence intonation and the voice
falls towards the end; a real SP0256 has none, measured flat at 108.9 Hz.
Text mode (`&EE`) keeps its intonation.

## Checking it

```sh
cd sp0256/host && make
./allo2dec --list                          # the whole table
./allo2dec HH1 EH LL OW PA4 WW RR1 LL DD1  # one stream, any timing
./cpc_stream /tmp/x.wav --emu              # through the protocol layer
```

`allo2dec` prints a complete DECtalk line, which a native DECtalk build will
speak directly.

## A halted SP0256-AL2 does not go silent

Measured, not inferred. `disk/src/REALCHIP.BAS` speaks EH, IH, AA and OW three
times each, two seconds apart with nothing written in between, and the line
output of a LambdaSpeak 3 with a real SP0256-AL2 fitted was recorded against
the same program running on LambdaSpeak AI.

The real part **keeps sounding for as long as it is left alone**:

```
  t=15.0s  rms  7388   lag 405 (108.9 Hz) ncc +0.96
  t=18.0s  rms 12848   lag 405 (108.9 Hz) ncc +0.99
  t=25.0s  rms 12188   lag 405 (108.9 Hz) ncc +0.99
```

Thirty-five seconds of recording, continuously loud from the first allophone to
the end, voiced at 108.9 Hz and correlating 0.99 against itself a period later.
Not hum -- 50 Hz would be lag 882 -- and not a noise floor, at an RMS of 7000
to 12800 against a peak of 29981.

And the sustain carries each allophone's own formants, which is what identifies
the mechanism. Energy per band, sampled 1.5 s into each gap, over three passes:

| | 200-600 | 600-1200 | 1200-2400 | 2400-4000 Hz |
| --- | ---: | ---: | ---: | ---: |
| EH | 1-3% | 34-36% | 46-49% | 13% |
| IH | 7-8% | 1-2% | 62-63% | 26% |
| AA | 0-1% | 9-10% | 84-85% | 3-4% |
| OW | 53-57% | 35-39% | 1% | 5-6% |

A distinct fingerprint each time. The sequencer stops fetching, but the filter
goes on being clocked with the last frame's coefficients and the pitch
excitation continues -- so the chip holds the sound it was making.

This firmware had it wrong, and said so in comments: the vendor core is
MAME-derived and returns zero whenever `halted` is set, and `docs/` previously
argued from that model that the gaps between allophones in Amstrad's SSA-1
demo were the CPC's feeding rate and nothing else. The gaps are the CPC's; the
silence in them was ours. **`sp0256_set_sustain()` now lets the filter run on,
which is all that was needed** (on the card the hold is bounded to 150 ms by
default since 2026-10-22, because the endless hum read as a drone; the console's
`o` selects the chip's own behaviour) -- `sp0256_micro()`'s HALT branch already parks
`filt.rpt` at 1, so the filter is re-entered continuously with the
coefficients it has, and a pending ALD is still picked up ahead of it.

Four attempts at faking this by looping recorded samples preceded the
measurement and are all deleted. They were worth the trouble only as a lesson:
every one of them failed on a property of the real envelope that nobody had
measured, and the fourth was still being tuned by ear when a two-minute
recording settled it.

### Still open

Our sustain is not yet demonstrably the chip's. Comparing each sustain against
its *own* allophone body, the real part holds its timbre and ours moves:

```
            ours body -> ours sustain      real body -> real sustain
  OW     36/49/ 1/12 -> 93/ 2/ 0/ 2       61/33/ 1/ 4 -> 53/39/ 1/ 5
  AA      0/56/31/11 ->  1/86/ 9/ 2        1/42/52/ 3 ->  0/ 9/85/ 3
```

Freezing `lpc12_update()`'s interpolation registers while halted was the
obvious candidate -- they add a per-frame delta to amplitude, period and the
reflection coefficients once per pitch period, which should not go on forever
once frames have stopped -- and it changed the output by not one byte, so the
final frame evidently has interpolation disabled already. That change was
reverted rather than left in looking useful.

What has to be separated before any of this can be called faithful: **our
allophone bodies already differ from the chip's**, before any sustain is
involved -- EH carries 41% of its energy above 2.4 kHz where the recording has
16%. Some of that is certainly the LambdaSpeak 3's own analog path, which has
two filter poles and the `SW2` switches in it, so absolute spectra across the
two recordings are not comparable. How much is the filter and how much is the
emulation is the next thing to measure, and it wants the SP0256's raw output
rather than a recording through an op-amp.
