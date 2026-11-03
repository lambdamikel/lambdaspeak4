/*  Replay a real PlayCity register stream through playcity.c.  GPL-3.
 *
 *      pcreplay trace.txt out.wav [rate]
 *      xz -dc emu/traces/reset10.txt.xz | pcreplay - out.wav
 *
 *  The trace is what emu/reset10.lua records while MAME plays ReSeT #10 --
 *  the PlayCity music disc -- as lines of "seconds address byte". Feeding it
 *  back in at the same times renders the same tune through our own chip and
 *  decode, so the result can be compared with MAME's own PlayCity audio.
 *
 *  This is the only test in the tree driven by software that was written for
 *  the real hardware rather than by us, which is exactly why it is worth
 *  having: it already caught a clock sequence our hand-written tests missed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "playcity.h"

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f);
                                         fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }

int main(int argc, char **argv)
{
    const char *tracef = argc > 1 ? argv[1] : NULL;
    const char *wavf   = argc > 2 ? argv[2] : NULL;
    const unsigned rate = (unsigned)(argc > 3 ? atoi(argv[3]) : 48000);
    playcity_t pc;
    FILE *t, *w;
    char line[128];
    double wt; unsigned wa, wd;
    unsigned long samples = 0, writes = 0, applied = 0, undecoded = 0;
    long peak = 0;
    double have = 0;

    if (!tracef || !wavf) { fprintf(stderr, "usage: pcreplay trace.txt out.wav [rate]\n"); return 2; }
    if (!strcmp(tracef, "-")) t = stdin;
    else if (!(t = fopen(tracef, "r"))) { perror(tracef); return 1; }
    if (!(w = fopen(wavf, "wb"))) { perror(wavf); return 1; }

    playcity_reset(&pc, rate);

    fputs("RIFF", w); put32(w, 0); fputs("WAVEfmt ", w);
    put32(w, 16); put16(w, 1); put16(w, 1); put32(w, rate);
    put32(w, rate * 2); put16(w, 2); put16(w, 16);
    fputs("data", w); put32(w, 0);

    /*  One pending write at a time: the trace is in time order, and a sample
     *  consumes every write whose timestamp has passed. */
    while (fgets(line, sizeof line, t)) {
        if (sscanf(line, "%lf %x %x", &wt, &wa, &wd) != 3) continue;
        writes++;
        while ((double)samples / rate < wt) {
            int16_t s = playcity_sample(&pc);
            if (s > peak) peak = s;
            if (-s > peak) peak = -s;
            put16(w, (uint16_t)s);
            samples++;
        }
        if (playcity_write(&pc, (uint16_t)wa, (uint8_t)wd)) applied++;
        else undecoded++;
        have = wt;
    }
    /*  A second of tail, so the last note is audible. */
    { unsigned long end = samples + rate;
      for (; samples < end; samples++) {
        int16_t s = playcity_sample(&pc);
        if (s > peak) peak = s;
        if (-s > peak) peak = -s;
        put16(w, (uint16_t)s);
      } }

    fseek(w, 4, SEEK_SET);  put32(w, (uint32_t)(36 + samples * 2));
    fseek(w, 40, SEEK_SET); put32(w, (uint32_t)(samples * 2));
    fclose(w);
    if (t != stdin) fclose(t);

    printf("%s: %lu writes over %.2f s\n", tracef, writes, have);
    printf("  decoded by playcity.c : %lu\n", applied);
    printf("  NOT ours              : %lu%s\n", undecoded,
           undecoded ? "   *** a port we do not answer ***" : "");
    printf("  clock constant        : %u%s\n", pc.constant,
           pc.clock_set ? "" : "   (never programmed!)");
    printf("  rendered              : %lu samples at %u Hz, peak %ld\n",
           samples, rate, peak);
    return undecoded ? 1 : 0;
}
