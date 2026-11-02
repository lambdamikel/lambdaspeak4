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
        for (i = 0; i < RATE / 10; i++) {
            int s = psg_sample(&p) > 2000;
            if (prev >= 0 && s != prev) edges++;
            prev = s;
        }
        checks++;
        printf("  %-44s %u transitions   %s\n",
               "register 7 = 3F holds DC, does not oscillate", edges,
               edges ? (fails++, "*** WRONG ***") : "ok");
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
