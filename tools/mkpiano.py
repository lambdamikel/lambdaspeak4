#!/usr/bin/env python3
"""Synthesise a piano note for the card's sample store.  GPL-3.

    mkpiano.py OUT.raw [--rate 16000] [--note 60] [--seconds 1.024]

Why synthesised rather than recorded: a sampled piano is somebody's recording,
and this repository ships no audio it does not own -- the same rule that keeps
the DK'tronics ROM off the demo disc. Additive synthesis of a struck string is
well understood and gets close enough at 8 bits.

What makes it read as a piano rather than an organ, in order of how much it
matters:

  * **higher partials decay faster.** This is the big one. A struck string
    loses its high harmonics first, so the tone starts bright and darkens as
    it rings. Hold a piano note and listen to it turn into a flute.
  * **an attack transient.** A few milliseconds of filtered noise for the
    hammer, under the first part of the tone.
  * **inharmonicity.** Real strings are stiff, so partial n sits a little
    above n times the fundamental. Small, but it is why a piano does not
    sound synthetic.
  * **two strings, slightly apart.** Pianos have two or three per note and
    they are never exactly in tune, which gives the slow beating that makes
    a held note feel alive.

Unsigned 8-bit with 127 as silence, padded to a whole 512-byte page, which is
what lambdadrum.h documents the store as holding.
"""
import sys, math, random, argparse

PAGE = 512
SILENCE = 127


def piano(rate, f0, n_samples):
    out = [0.0] * n_samples
    random.seed(1)                      # the same note every build

    # Partial n: amplitude 1/n^1.4, decay time shortened with n, and lifted
    # off n*f0 by the string's stiffness.
    B = 2.0e-4                          # inharmonicity coefficient
    base_decay = 1.6                    # seconds for the fundamental
    for string, detune in ((0, 1.0), (1, 1.0006)):
        for n in range(1, 17):
            f = f0 * n * detune * math.sqrt(1.0 + B * n * n)
            if f > rate * 0.45:
                break
            amp = 0.5 / (n ** 1.4)
            tau = base_decay / (1.0 + 0.55 * (n - 1))
            phase = random.uniform(0, 2 * math.pi)
            w = 2.0 * math.pi * f / rate
            for i in range(n_samples):
                out[i] += amp * math.exp(-i / (tau * rate)) * math.sin(w * i + phase)

    # The hammer: a few milliseconds of noise, shaped so it is a thump and
    # not a click.
    hammer = int(0.006 * rate)
    for i in range(hammer):
        out[i] += 0.35 * random.uniform(-1, 1) * (1.0 - i / hammer) ** 2

    # A short fade in, so the very first sample is not a step, and a fade out
    # so the end of the sample does not click when playback stops.
    for i in range(min(16, n_samples)):
        out[i] *= i / 16.0
    tail = int(0.02 * rate)
    for i in range(tail):
        out[n_samples - 1 - i] *= i / tail

    peak = max(abs(v) for v in out) or 1.0
    return [max(0, min(255, int(round(SILENCE + 126.0 * v / peak)))) for v in out]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dst')
    ap.add_argument('--rate', type=int, default=16000)
    ap.add_argument('--note', type=int, default=60, help='MIDI note (60 = C4)')
    ap.add_argument('--seconds', type=float, default=1.024)
    a = ap.parse_args()

    f0 = 440.0 * 2.0 ** ((a.note - 69) / 12.0)
    n = int(a.seconds * a.rate)
    pcm = piano(a.rate, f0, n)
    pages = (len(pcm) + PAGE - 1) // PAGE
    pcm += [SILENCE] * (pages * PAGE - len(pcm))

    open(a.dst, 'wb').write(bytes(pcm))
    print(f'  {a.dst}: {len(pcm)} bytes = {pages} pages')
    print(f'  note {a.note} is {f0:.2f} Hz, {a.seconds:.3f} s at {a.rate} Hz')
    print(f'  rate parameter {a.rate // 125}, root note {a.note}')


if __name__ == '__main__':
    main()
