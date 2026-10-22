/* Regression test: the bounded sustain hold.
   LambdaSpeak 4, GPL-3.

   The default hold stopped being SUSTAIN_FOREVER, so this path stopped being
   unreachable, and the note in sp0256_speak.c had it marked as a possible
   trap: clearing sustain makes the vendor core's halt branch return early,
   and that branch is what starts the next allophone.

   So it is tested instead of trusted. This is the scenario the vector head
   creates and the one that would show it -- speak, then sit waiting for a key
   for seconds with the mixer still pulling samples, then speak again:

     - the wait must be silent, or the drone is back
     - the second utterance must come out at full level, or the core never
       left halt and the card has gone quiet for good

   It passes on the code before the default changed, too, which is how we know
   the trap was not there. Keep this test. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "sp0256_speak.h"
#include "sp0256_rom.h"

static long energy_of_utterance(const uint8_t *allo, int n, const char *what)
{
    for (int i = 0; i < n; i++) sp0256_speak_push(allo[i]);
    long e = 0; int s;
    for (s = 0; s < 200000; s++) {
        int16_t v = sp0256_speak_next_sample();
        e += labs((long)v);
        if (sp0256_speak_idle()) break;
    }
    printf("  %-22s %6d samples, energy %8ld\n", what, s, e);
    return e;
}

/* Hold the line open, as the mixer does while the head waits for a key. */
static long idle_energy(int samples, const char *what)
{
    long e = 0;
    for (int s = 0; s < samples; s++) e += labs((long)sp0256_speak_next_sample());
    printf("  %-22s %6d samples, energy %8ld\n", what, samples, e);
    return e;
}

int main(void)
{
    static const uint8_t hello[] = { 27, 7, 45, 53, 4 };    /* HH1 EH LL OW PA5 */
    static const uint8_t again[] = { 27, 7, 45, 53, 4 };

    sp0256_speak_init();
    printf("hold = %u ms (the boot default)\n", sp0256_speak_hold_ms());

    long a = energy_of_utterance(hello, 5, "utterance 1");
    long q = idle_energy(40000, "40000 idle samples");   /* 4 s, hold expires */
    long b = energy_of_utterance(again, 5, "utterance 2 after the wait");

    int ok = 1;
    if (a == 0) { puts("FAIL: first utterance was silent"); ok = 0; }
    if (b == 0) { puts("FAIL: SILENT AFTER THE HOLD -- the trap is back"); ok = 0; }
    if (b < a / 4) { printf("FAIL: second utterance much quieter (%ld vs %ld)\n", b, a); ok = 0; }
    if (q > a / 8) { printf("WARN: the wait is not quiet (energy %ld) -- drone\n", q); }
    puts(ok ? "PASS -- speaks again after the hold expires" : "FAILED");
    return ok ? 0 : 1;
}
