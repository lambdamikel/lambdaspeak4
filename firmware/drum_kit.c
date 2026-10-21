/*  A kit, synthesised on the card, and a way to hear it.  LambdaSpeak 4, GPL-3.
 *
 *  Stage 5 in docs/board.md reads "LambdaDrum, after uploading a kit with
 *  &FE", which means a sample disk and a slow transfer over the CPC bus
 *  before anything can be heard. That is the wrong order for bring-up: it
 *  tests the upload protocol and the engine and the analog path all at once,
 *  and a silence could be any of them.
 *
 *  So the kit is generated here instead, from the same five functions the host
 *  renderer uses (sp0256/host/drum_demo.c), and triggered from the USB
 *  console. That isolates the parts worth doing first -- the flash store, the
 *  engine, the mixer and the analog chain -- with no CPC involved at all. The
 *  &FE upload path is then a separate question, which is how every other step
 *  on that list is staged.
 */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "lambdadrum.h"
#include "audio_mix.h"
#include "drum_kit.h"

#define KIT_RATE 16000u              /* what the kit is "recorded" at */

/* Page numbers, matching the host renderer so both describe the same kit.
   Page 0 cannot hold samples: 0 is the protocol's parameter separator. */
enum { P_KICK = 1, P_SNARE = 8, P_HAT = 16, P_TOM = 20, P_TONE = 32 };

static uint8_t n_kick, n_snare, n_hat, n_tom, n_tone;

/* The largest voice is 400 ms at 16 kHz, so 13 pages. One buffer, reused, and
   one ld_store_write per sample: that function commits on every call, and a
   page-at-a-time loop would erase the same sector thirteen times over. */
static uint8_t page_buf[16u * LD_PAGE_BYTES];

static uint32_t pages_for(uint32_t bytes)
{
    return (bytes + LD_PAGE_BYTES - 1) / LD_PAGE_BYTES;
}

/* A cheap deterministic noise source. rand() would do, but this keeps the
   snare and the hat identical to each other's runs and to the host's shape
   without dragging in libc's generator. */
static uint32_t rnd_state = 0x12345678u;
static double rnd_bipolar(void)
{
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return (double)(int32_t)(rnd_state >> 1) / 1073741824.0 - 1.0;
}

static double f_kick (double t, double e) { return sin(2*M_PI*(45+80*exp(-t*38))*t) * e; }
static double f_snare(double t, double e) { return (0.6*rnd_bipolar() + 0.4*sin(2*M_PI*185*t)) * e; }
static double f_hat  (double t, double e) { (void)t; return rnd_bipolar() * e * e; }
static double f_tom  (double t, double e) { return sin(2*M_PI*(95+70*exp(-t*22))*t) * e; }
static double f_tone (double t, double e)
{
    return (sin(2*M_PI*261.63*t) + 0.4*sin(2*M_PI*523.26*t)
                                 + 0.2*sin(2*M_PI*784.9*t)) * e / 1.6;
}

/* Unsigned 8-bit with 127 as silence, and a part-used page padded with 127,
   exactly as the EEPROM held it. */
static uint32_t gen(uint32_t ms, double (*f)(double, double))
{
    const uint32_t n   = KIT_RATE * ms / 1000u;
    const uint32_t pad = pages_for(n) * LD_PAGE_BYTES;
    uint32_t i;

    for (i = 0; i < n; i++) {
        const double t   = (double)i / KIT_RATE;
        const double env = pow(1.0 - (double)i / n, 2.2);
        const int    s   = 127 + (int)lrint(f(t, env) * 120.0);
        page_buf[i] = (uint8_t)(s < 0 ? 0 : (s > 254 ? 254 : s));
    }
    memset(page_buf + n, 127, pad - n);
    return pages_for(n);
}

static uint8_t put(uint8_t page, uint32_t ms, double (*f)(double, double))
{
    const uint32_t pages = gen(ms, f);
    ld_store_write((uint32_t)page * LD_PAGE_BYTES, page_buf, pages * LD_PAGE_BYTES);
    return (uint8_t)pages;
}

void drum_kit_build(void)
{
    puts("kit: generating into flash -- the CPC must be idle, because an");
    puts("     erase stalls XIP and the ROM responder reads its image from it");

    n_kick  = put(P_KICK,  180, f_kick);
    n_snare = put(P_SNARE, 150, f_snare);
    n_hat   = put(P_HAT,    60, f_hat);
    n_tom   = put(P_TOM,   200, f_tom);
    n_tone  = put(P_TONE,  400, f_tone);

    /* Note mode cannot work from page numbers alone: it has to know what rate
       a sample was recorded at and what pitch that sounds. */
    { const ld_sample_t tone = { P_TONE, n_tone, KIT_RATE, 60 };   /* C4 */
      const ld_sample_t kick = { P_KICK, n_kick, KIT_RATE, 60 };
      ld_set_sample(0, &tone);
      ld_set_sample(1, &kick); }

    printf("kit: kick p%u+%u  snare p%u+%u  hat p%u+%u  tom p%u+%u  tone p%u+%u\n",
           P_KICK, n_kick, P_SNARE, n_snare, P_HAT, n_hat,
           P_TOM, n_tom, P_TONE, n_tone);
    printf("kit: store reads back %02x %02x %02x at page %u (127 = silence)\n",
           ld_store()[P_KICK * LD_PAGE_BYTES],
           ld_store()[P_KICK * LD_PAGE_BYTES + 1],
           ld_store()[P_KICK * LD_PAGE_BYTES + 2], P_KICK);
}

/*  Patterns, advanced from the main loop.
 *
 *  Not with sleep_ms: the main loop is what refills the audio buffers, so a
 *  console command that blocks for a beat starves the thing it is testing.
 *  Same reason greet.c is a state machine.  */
static enum { D_IDLE, D_BEAT, D_SCALE, D_TIME } st;
static uint32_t step, next_ms, t_start;

static const uint8_t scale[] = { 60,62,64,65,67,69,71,72 };

void drum_kit_play(int which)
{
    if (!n_kick) { puts("kit: build it first with 'k'"); return; }
    ld_set_voices(8);
    ld_stop_all();
    st      = which ? D_SCALE : D_BEAT;
    step    = 0;
    next_ms = to_ms_since_boot(get_absolute_time());
    puts(which ? "kit: a chromatic-ish scale, note mode, sample 1"
               : "kit: four bars -- kick, snare, hat, tom");
}

/*  How long does a sample actually take to play?
 *
 *  The one thing about this engine that cannot be judged by ear. The tone
 *  voice is 13 pages, 6656 bytes, recorded at 16 kHz, so triggered at its own
 *  root note it must last 6656/16000 = 416 ms. Were the output rate wrong by
 *  the factor that ld_init() not being called would have caused -- 11025
 *  against the mixer's 22050 -- it would finish in 208 ms and sound an octave
 *  sharp, which on a synthesised tone is entirely plausible. So measure it. */
void drum_kit_timecheck(void)
{
    if (!n_tone) { puts("kit: build it first with 'k'"); return; }
    ld_set_voices(8);
    ld_stop_all();
    ld_trigger_note(0, 0, 60, 200);      /* sample 1, its own root note */
    st      = D_TIME;
    t_start = to_ms_since_boot(get_absolute_time());
    printf("kit: timing the tone at its root note -- %u pages at %u Hz "
           "should be %u ms\n", n_tone, KIT_RATE,
           (unsigned)((uint32_t)n_tone * LD_PAGE_BYTES * 1000u / KIT_RATE));
}

void drum_kit_tick(void)
{
    uint32_t now;

    if (st == D_IDLE) return;

    if (st == D_TIME) {
        if (ld_active_voices()) return;
        { const uint32_t ms  = to_ms_since_boot(get_absolute_time()) - t_start;
          const uint32_t exp = (uint32_t)n_tone * LD_PAGE_BYTES * 1000u / KIT_RATE;
          printf("kit: played for %u ms, expected %u -- %s\n", ms, exp,
                 (ms + 25u >= exp && ms <= exp + 25u) ? "ok"
                 : (ms * 2u + 40u >= exp && ms * 2u <= exp + 40u)
                     ? "HALF: the output rate is wrong, an octave sharp"
                     : "off"); }
        st = D_IDLE;
        return;
    }
    now = to_ms_since_boot(get_absolute_time());
    if ((int32_t)(now - next_ms) < 0) return;

    if (st == D_BEAT) {
        /* 125 ms a step, so 120 bpm in sixteenths of a bar. Rate byte 128 is
           16 kHz, the rate the kit was generated at, so these play at pitch. */
        const uint32_t s = step & 15u;
        if (s % 4 == 0)            ld_trigger_hz(0, P_KICK,  n_kick,  128);
        if (s % 8 == 4)            ld_trigger_hz(1, P_SNARE, n_snare, 128);
        if (s % 2 == 0)            ld_trigger_hz(2, P_HAT,   n_hat,   128);
        if (s == 14)               ld_trigger_hz(3, P_TOM,   n_tom,   128);
        next_ms += 125;
        if (++step >= 64) { st = D_IDLE; puts("kit: done"); }
        return;
    }

    ld_trigger_note((unsigned)(step % 8u), 0, scale[step % 8u], 200);
    next_ms += 300;
    if (++step >= sizeof scale) { st = D_IDLE; puts("kit: done"); }
}
