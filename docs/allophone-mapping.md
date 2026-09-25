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
Three cases caught LambdaSpeak 3:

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

Eleven of the 64 entries changed:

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
now emits phonemes with no separator and takes word breaks from the pause
codes instead.

**All five pause codes rendered identically.** PA1 through PA5 were mapped to
`_` in the table but emitted as a bare space, and the line that would have
given them their durations was commented out. PA1 (6.4 ms) and PA5 (198.4 ms)
therefore sounded exactly the same — measured at 676.2 ms for the same test
phrase in all five cases. They now come out at 682.6, 721.3 and 875.8 ms for
PA1, PA3 and PA5, which is the rhythm the stream's author wrote.

Pauses of 90 ms and over (PA4, PA5) also get a word boundary, since those are
the ones SP0256 programs use between words; the shorter ones are stop
closures inside a word and stay inline.

## Timing modes

`ls4_proto_set_allo_timing()` selects how much of the SP0256's own timing to
impose, since holding DECtalk to a chip's allophone lengths is a trade of
naturalness for fidelity:

| mode | effect |
|---|---|
| `NONE` | DECtalk chooses every duration; smoothest, least faithful |
| `PAUSES` | pauses keep their lengths, phonemes run free — **the default** |
| `FULL` | every allophone held to its datasheet length |

In `FULL`, the 66 ms vowel onset is subtracted where there is room for it, so
long vowels land near their true length instead of running over.

## Checking it

```sh
cd sp0256/host && make
./allo2dec --list                          # the whole table
./allo2dec HH1 EH LL OW PA4 WW RR1 LL DD1  # one stream, any timing
./cpc_stream /tmp/x.wav --emu              # through the protocol layer
```

`allo2dec` prints a complete DECtalk line, which a native DECtalk build will
speak directly.
