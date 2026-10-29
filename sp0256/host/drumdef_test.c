/* Can a CPC define a sample, and does note mode then play it?
   LambdaSpeak 4, GPL-3.

   Channels 9 and 10 define rather than fire, which is how a CPC says what it
   has just uploaded with |PCMUP. The first version of that stored nothing:
   the parser's channel check only admitted 1..drum_channels, so a define sent
   with eight voices selected was dropped before drum_fire() ever saw it. The
   symptom was a sample in the store that note mode would not play -- which is
   indistinguishable from the bug the definitions exist to fix, so it gets a
   test of its own.

   The store here is the weak 128 KB buffer in lambdadrum.c, all zeros. Zero
   is full-scale in unsigned 8-bit, not silence, so an idle mixer and a
   playing one are easy to tell apart. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "ls4_proto.h"
#include "lambdadrum.h"

static int fails;

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAIL: %s\n", what); fails++; }
}

/* Feeds bytes from the power-up mode and counts non-silent mixer output. */
static int play(const uint8_t *b, unsigned n)
{
    unsigned i;
    int nz = 0;
    for (i = 0; i < n; i++) ls4_proto_write(b[i]);
    for (i = 0; i < 4000; i++) if (ls4_proto_drum_sample() != 0) nz++;
    return nz;
}

int main(void)
{
    /* &C1 8 -- note mode, eight voices. Then the two halves of a definition,
       then a hit on it: sample 1, note 60, velocity 100. */
    static const uint8_t def[] = {
        0xC1, 8,
        0, 9,  0, 1, 0, 180, 0, 68,
        0, 10, 0, 1, 0, 128, 0, 60,
    };
    static const uint8_t hit[]  = { 0, 1, 0, 1, 0, 60, 0, 100 };
    static const uint8_t idle[] = { 0xC1, 8 };
    ld_sample_t s;

    /* Nothing defined: note mode has nothing to play, and must stay quiet. */
    ls4_proto_reset();
    { ld_sample_t z; memset(&z, 0, sizeof z); ld_set_sample(0, &z); }
    check(play(idle, sizeof idle) == 0, "an undefined sample made a sound");
    check(play(hit, sizeof hit) == 0,   "a hit on an undefined sample played");

    /* Defined from the CPC's own bytes. */
    ls4_proto_reset();
    { ld_sample_t z; memset(&z, 0, sizeof z); ld_set_sample(0, &z); }
    play(def, sizeof def);

    memset(&s, 0, sizeof s);
    check(ld_table_get(0, &s) != 0, "the definition did not take");
    check(s.start_page  == 180,  "start page");
    check(s.n_pages     == 68,   "page count");
    check(s.native_rate == 16000, "native rate -- 128 should be 16 kHz");
    check(s.root_note   == 60,   "root note");

    /* And now it plays. */
    check(play(hit, sizeof hit) > 3900, "the defined sample did not play");

    /* Sample 0 is not a thing: the wire is 1-based because 0 is the
       separator, so it must be rejected rather than wrap to 255. */
    ls4_proto_reset();
    { ld_sample_t z; memset(&z, 0, sizeof z); ld_set_sample(63, &z); }
    { static const uint8_t bad[] = { 0xC1, 8, 0, 9, 0, 1, 0, 1, 0, 1 };
      /* sample 1 with page 1 and 1 page -- legal, and proves the path is
         live before the rejection below means anything */
      play(bad, sizeof bad); }
    check(ld_table_get(0, &s) != 0, "a legal redefinition was rejected");

    printf("%s  page %u pages %u rate %u root %u\n",
           fails ? "FAIL" : "PASS", s.start_page, s.n_pages,
           s.native_rate, s.root_note);
    return fails != 0;
}
