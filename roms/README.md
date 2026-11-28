# roms/

Where `tools/romloader.py` looks for the images its slot pulldowns offer.

Each slot's pulldown lists `empty`, one entry per image found, and `file…`.
Three images live in Mike's other public repos, so nothing needs to be here
for the usual jobs: a checkout of them beside this one is used if it is
there, and otherwise the loader downloads the image from GitHub the first
time it is picked (`tools/fetch.py`, checked against `tools/fetch.json`):

| Pulldown entry | Found at |
| --- | --- |
| `head` | `../animated-speaking-cpc-vector-head/rom/VHLSAI.ROM` |
| `ls3` | `../LambdaSpeak3/cpc/tfm/LS3.ROM` |
| `dk` | `../LambdaSpeak3/cpc/dktronics/DKSPEECH.ROM` |
| `lsai` | `roms/LSAI.ROM` |
| `ssa1` | `roms/SSA1.ROM` — see below |
| `amsdos` | `roms/AMSDOS.ROM`, else `~/Downloads/CPC SYSTEM ROMS/AMSDOS_0.5.zip` if present |
| `parados` | `roms/PARADOS.ROM`, else `~/Downloads/CPC SYSTEM ROMS/Parados.zip` if present |

A path may name a ROM inside a zip -- `archive.zip::MEMBER` in `BUILTINS` --
because that is how system ROMs are kept. `amsdos` and `parados` are the
**disc ROMs**: the loader puts either one in as ROM 7, silences the other,
and offers 7 to nothing else. See [`docs/console.md`](../docs/console.md),
*The loader: ROMs, flash discs and drum kits*.

An image that is not there is left out of the pulldown rather than offered
and broken — changing a pulldown is what triggers the load, so a dead entry
would be worse than a missing one. Drop the file in here and the entry
appears. No code change.

Each entry's paths are a list in `BUILTINS`, first match wins, and the
sibling-repo path comes first — so a copy left here never shadows the freshly
built one. After those comes the download cache, `~/.cache/lambdaspeak4`, and
only then the download itself. AMSDOS and Parados are never downloaded:
they are not ours to publish, so they come from wherever you keep them.

**There is no SSA-1 ROM, and there never was.** The Amstrad SSA-1 shipped its
software on tape and disc, not in an expansion ROM; `LambdaSpeak/cpc/ssa1/`
has the disc and the manual. The entry is listed here because an SSA-1
flavoured ROM is a reasonable thing to build for this card. Meanwhile the
card's own `lsai` speaks in every mode, and `dk` is the DK'tronics one.

Images must be exactly 16384 bytes with a CPC ROM header: type 0, 1 or 2 and
a name-table pointer at `&C004`. The loader checks both and logs what a CPC
would make of the file — its name, type, version and RSX commands — and will
not send one that fails.

The same header bytes and name-table address are how the loader recognises an
image already sitting in a slot, which is what lets each pulldown come up
showing what is in it.

## known.json

Written by the loader whenever it sends a file: a fingerprint — the four
header bytes and the name-table address, joined by `|` — mapped to the files
stored under it, newest first. That is how a ROM you uploaded last week is
still named in a slot today, which the card cannot tell you by itself.

It holds absolute local paths, so it is gitignored. Deleting it loses nothing
but the names; an entry whose file has moved or changed is ignored rather
than believed.

Six bytes is a weak identity, and the file keeps a *list* per fingerprint for
that reason. When two known files answer to one fingerprint the loader says so
and names neither. Its ROM number can still be changed: renumbering uses the
console's `N`, which sends no image (since 2026-11-04).
