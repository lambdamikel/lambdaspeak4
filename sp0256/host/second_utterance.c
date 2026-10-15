/* Regression test: make the chip speak TWICE.
   LambdaSpeak 4, GPL-3.

   This is the test that was missing. render_wav queues every allophone up
   front and stops as soon as the chip goes idle, so it never asks for a second
   utterance -- and the vendored core deadlocked on exactly that, with a
   command pending in the ALD that could never be fetched. The first utterance
   played; everything after it was silence. See vendor/README-VENDOR.md and
   GmEsoft/SP0256_CTS256A-AL2#8.

   Found on real Apple II hardware in the Perfect Paul ][ port, not here --
   LambdaSpeak 4 has never run on a CPC, so &E1/&E2 would have hit it on the
   first machine that spoke two sentences. Keep this test. */

#include <stdio.h>
#include <stdint.h>
#include "sp0256_speak.h"
#include "sp0256_rom.h"

static int drain(const char *what)
{
    for (long s = 0; s < 400000L; s++) {          /* 40 s at 10 kHz */
        (void)sp0256_speak_next_sample();
        if (sp0256_speak_idle()) {
            printf("  %-12s idle after %ld samples\n", what, s);
            return 0;
        }
    }
    printf("  %-12s STUCK: queued=%d lrq=%d sby=%d\n", what,
           sp0256_speak_queued(), sp0256_speak_lrq(), sp0256_speak_sby());
    return 1;
}

static int push_names(const char *names)
{
    int n = 0;
    char tok[8];
    size_t k = 0u;
    for (const char *p = names; ; ++p) {
        if (*p != '\0' && *p != ' ') {
            if (k + 1u < sizeof tok) tok[k++] = *p;
            continue;
        }
        if (k > 0u) {
            tok[k] = '\0';
            const int code = sp0256_al2_lookup(tok);
            if (code < 0) { printf("  unknown allophone \"%s\"\n", tok); return -1; }
            sp0256_speak_push((uint8_t)code);
            ++n;
            k = 0u;
        }
        if (*p == '\0') break;
    }
    return n;
}

int main(void)
{
    sp0256_speak_init();

    printf("utterance 1: %d allophones\n", push_names("PP ER1 FF IH KK2 TT2 PA5"));
    int bad = drain("utterance 1");

    printf("utterance 2: %d allophones\n", push_names("HH1 EH LL OW PA5"));
    bad |= drain("utterance 2");

    puts(bad ? "FAIL" : "PASS");
    return bad;
}
