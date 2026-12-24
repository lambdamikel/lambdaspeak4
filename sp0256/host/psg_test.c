/*  Does psg.c make the right notes?  GPL-3.
 *
 *  The one check that matters is pitch, because a PSG that is a semitone out
 *  sounds fine on its own and wrong against the CPC's own AY -- and PlayCity
 *  is six channels playing beside the machine's three.
 *
 *  So the test does not compare against my own arithmetic. It renders, counts
 *  the edges and asks whether the frequency is the one the CPC's published
 *  note table says that period produces. Middle C is period 239, and if 239
 *  does not come out at 261.6 Hz then the divider is wrong no matter how
 *  reasonable the formula looked.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "psg.h"

static int fails, checks;

/*  Render a second and count low-to-high transitions: for a square wave that
 *  is the frequency directly. */
static double measure(psg_t *p, unsigned rate, double seconds)
{
    const unsigned n = (unsigned)(rate * seconds);
    unsigned i, edges = 0;
    int prev = 0;
    for (i = 0; i < n; i++) {
        int s = psg_sample(p) > 2000 ? 1 : 0;
        if (s && !prev) edges++;
        prev = s;
    }
    return edges / seconds;
}

static void note(const char *what, double got, double want, double tol)
{
    const int ok = (got > want - tol) && (got < want + tol);
    checks++;
    if (!ok) fails++;
    printf("  %-44s %8.2f Hz   want %8.2f   %s\n",
           what, got, want, ok ? "ok" : "*** WRONG ***");
}

static void setup_tone(psg_t *p, unsigned period, unsigned amp)
{
    psg_select(p, 0); psg_write(p, (uint8_t)(period & 0xFF));
    psg_select(p, 1); psg_write(p, (uint8_t)((period >> 8) & 0x0F));
    psg_select(p, 7); psg_write(p, 0x3E);      /* tone A on, everything else off */
    psg_select(p, 8); psg_write(p, (uint8_t)amp);
}

int main(void)
{
    const unsigned RATE = 192000;
    psg_t p;

    puts("psg.c, measured rather than asserted:");

    /*  The CPC's own note table: middle C is 239, A above it is 142.
     *  f = clock / (16 * period), with the CPC's 1 MHz PSG clock. */
    psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, 15);
    note("middle C, period 239 at 1 MHz", measure(&p, RATE, 1.0), 261.58, 1.5);

    psg_reset(&p, 1000000u, RATE); setup_tone(&p, 142, 15);
    note("A 440, period 142 at 1 MHz", measure(&p, RATE, 1.0), 440.14, 2.0);

    psg_reset(&p, 1000000u, RATE); setup_tone(&p, 119, 15);
    note("C an octave up, period 119", measure(&p, RATE, 1.0), 525.21, 2.5);

    /*  The clock is the thing PlayCity software has to set, and getting it
     *  wrong is a whole key out. At the 2 MHz it powers up with, the same
     *  period is an octave high -- which is exactly why a tune written for a
     *  CPC sounds like an Atari ST until the CTC is programmed. */
    psg_reset(&p, 2000000u, RATE); setup_tone(&p, 239, 15);
    note("the same period at the 2 MHz power-up clock",
         measure(&p, RATE, 1.0), 523.17, 3.0);

    psg_reset(&p, psg_clock_for_index(1), RATE); setup_tone(&p, 239, 15);
    note("clock index 1 is the CPC", measure(&p, RATE, 1.0), 261.58, 1.5);

    checks++;
    if (psg_clock_for_index(1) != 1000000u) { fails++; puts("  index 1 is not 1 MHz"); }

    /*  Register 7 disables with a ONE, and a channel with BOTH tone and
     *  noise disabled does not go quiet -- it outputs its amplitude as DC.
     *  That is the real chip: the mixer is (tone OR toneOff) AND (noise OR
     *  noiseOff), so turning both off leaves a constant 1. It is how AY
     *  sample playback works, and this test originally asserted silence and
     *  was simply wrong about the hardware. What must be true is that the
     *  tone stops MOVING. */
    {
        unsigned i, edges = 0; int prev = -1;
        psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, 15);
        psg_select(&p, 7); psg_write(&p, 0x3F);     /* both sources off */
        /*  The step up to that DC is a filtered edge, 16 samples long. After
         *  it not one sample may differ from the next. */
        for (i = 0; i < 32; i++) psg_sample(&p);
        for (i = 0; i < RATE / 10; i++) {
            int s = psg_sample(&p);
            if (prev >= 0 && s != prev) edges++;
            prev = s;
        }
        checks++;
        printf("  %-44s %u transitions   %s\n",
               "register 7 = 3F holds DC, does not oscillate", edges,
               edges ? (fails++, "*** WRONG ***") : "ok");
    }

    /*  What is not the note must be far below it. Averaging the chip over each
     *  sample left 19 dB here, which is the noise Mike heard behind ReSeT #10. */
    {
        enum { N = 22050 };              /* the card's own rate */
        static double x[N];
        const double f0 = 1750000.0 / (16 * 41);
        double mean = 0, total = 0, w1 = 0, w2 = 0, note = 0, db;
        unsigned i, h;
        psg_reset(&p, 1750000u, N); setup_tone(&p, 41, 15);
        for (i = 0; i < 100; i++) psg_sample(&p);
        for (i = 0; i < N; i++) mean += (x[i] = psg_sample(&p)) / N;
        for (i = 0; i < N; i++) {
            const double a = 2 * M_PI * i / N, w = .42 - .5 * cos(a) + .08 * cos(2 * a);
            x[i] = (x[i] - mean) * w; w1 += w; w2 += w * w; total += x[i] * x[i];
        }
        total /= w2;
        for (h = 1; h * f0 < N / 2; h++) {
            double re = 0, im = 0;
            for (i = 0; i < N; i++) {
                re += x[i] * cos(2 * M_PI * h * f0 * i / N);
                im += x[i] * sin(2 * M_PI * h * f0 * i / N);
            }
            note += 2 * (re * re + im * im) / (w1 * w1);
        }
        db = 10 * log10(note / fabs(total - note));
        checks++;
        printf("  %-44s %.1f dB over the rest   %s\n", "a 2.7 kHz note is clean", db,
               db > 40 ? "ok" : (fails++, "*** WRONG ***"));
    }

    /*  The envelope's speed: one ramp is 256 x period clocks. It was 32 times
     *  that until 2026-12-23, and "an envelope has to move" below was content. */
    {
        unsigned i, ramps = 0; int prev = 1;
        psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, 16);
        psg_select(&p, 7);  psg_write(&p, 0x3F);
        psg_select(&p, 11); psg_write(&p, 100);
        psg_select(&p, 13); psg_write(&p, 8);       /* down, again and again */
        for (i = 0; i < RATE; i++) {
            int s = psg_sample(&p) > 5000;
            if (s && !prev) ramps++;
            prev = s;
        }
        checks++;
        printf("  %-44s %u a second   want 39     %s\n", "envelope period 100 at 1 MHz", ramps,
               (ramps >= 38 && ramps <= 40) ? "ok" : (fails++, "*** WRONG ***"));
    }

    /*  Where each shape comes to rest: 11 and 13 stay loud. */
    {
        static const uint8_t shape[] = { 0, 4, 9, 11, 13, 15 }, loud[] = { 0, 0, 0, 1, 1, 0 };
        unsigned i, k, bad = 0;
        for (k = 0; k < sizeof shape; k++) {
            int s = 0;
            psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, 16);
            psg_select(&p, 7);  psg_write(&p, 0x3F);
            psg_select(&p, 11); psg_write(&p, 10);
            psg_select(&p, 13); psg_write(&p, shape[k]);
            for (i = 0; i < RATE / 10; i++) s = psg_sample(&p);
            if ((s > 10000) != loud[k] || (!loud[k] && s > 1)) bad++;
        }
        checks++;
        printf("  %-44s %u wrong of 6             %s\n", "held envelopes rest where they should", bad,
               bad ? (fails++, "*** WRONG ***") : "ok");
    }

    /*  3 dB a volume, as a YMZ294 has. */
    {
        int v[2], k; unsigned i;
        for (k = 0; k < 2; k++) {
            psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, k ? 7 : 15);
            psg_select(&p, 7); psg_write(&p, 0x3F);
            for (i = 0; i < 64; i++) v[k] = psg_sample(&p);
        }
        checks++;
        printf("  %-44s %.1f dB   want 24.0        %s\n", "volume 7 is eight steps below 15",
               20 * log10((double)v[0] / v[1]), fabs(20 * log10((double)v[0] / v[1]) - 24) < .3
               ? "ok" : (fails++, "*** WRONG ***"));
    }

    /*  Amplitude 0 is silent even with the tone running. */
    {
        unsigned i, loud = 0;
        psg_reset(&p, 1000000u, RATE); setup_tone(&p, 239, 0);
        for (i = 0; i < RATE / 10; i++) if (psg_sample(&p) > 2000) loud++;
        checks++;
        printf("  %-44s %u loud samples    %s\n",
               "amplitude 0 is silent", loud,
               loud ? (fails++, "*** WRONG ***") : "ok");
    }

    /*  Noise must actually be noisy -- a stuck LFSR renders as a tone and is
     *  easy not to notice by ear. */
    {
        unsigned i, edges = 0; int prev = 0;
        psg_reset(&p, 1000000u, RATE);
        psg_select(&p, 6); psg_write(&p, 5);        /* noise period */
        psg_select(&p, 7); psg_write(&p, 0x37);     /* noise A only */
        psg_select(&p, 8); psg_write(&p, 15);
        for (i = 0; i < RATE; i++) {
            int s = psg_sample(&p) > 2000;
            if (s != prev) edges++;
            prev = s;
        }
        checks++;
        printf("  %-44s %u transitions   %s\n", "noise runs", edges,
               (edges > 500 && edges < 60000) ? "ok" : (fails++, "*** WRONG ***"));
    }

    /*  An envelope has to move. Shape 10 is the repeating triangle. */
    {
        unsigned i; int16_t lo = 32767, hi = -32768;
        psg_reset(&p, 1000000u, RATE);
        psg_select(&p, 0);  psg_write(&p, 50);
        psg_select(&p, 7);  psg_write(&p, 0x3E);
        psg_select(&p, 8);  psg_write(&p, 0x10);    /* use the envelope */
        psg_select(&p, 11); psg_write(&p, 0x00);
        psg_select(&p, 12); psg_write(&p, 0x10);
        psg_select(&p, 13); psg_write(&p, 10);
        for (i = 0; i < RATE; i++) {
            int16_t s = psg_sample(&p);
            if (s < lo) lo = s;
            if (s > hi) hi = s;
        }
        checks++;
        printf("  %-44s %d..%d           %s\n", "envelope sweeps", lo, hi,
               (hi - lo > 1000) ? "ok" : (fails++, "*** WRONG ***"));
    }

    printf("\n%d checks, %d failures -- %s\n", checks, fails,
           fails ? "*** FAILED ***" : "the PSG is in tune");
    return fails ? 1 : 0;
}
