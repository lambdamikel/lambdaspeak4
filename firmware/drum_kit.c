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
#include "hardware/flash.h"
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
      ld_table_set(0, &tone, "tone");
      ld_table_set(1, &kick, "kick"); }
    ld_table_save();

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
static uint32_t step, next_ms, t_start, t_expect;

static const uint8_t scale[] = { 60,62,64,65,67,69,71,72 };

/* Find a voice by name, so a pattern describes itself rather than hard-coding
   page numbers that belong to whichever kit happens to be loaded. Returns -1
   if this kit has nothing by that name. */
static int slot(const char *want)
{
    const int n = ld_table_count();
    int i, k;
    for (i = 0; i < n; i++) {
        const char *have = ld_table_name((unsigned)i);
        for (k = 0; want[k] && have[k] && want[k] == have[k]; k++) { }
        if (!want[k] && !have[k]) return i;
    }
    return -1;
}

/* Trigger a named voice at its own root note, which is its recorded pitch. */
static void hit(const char *name, unsigned voice, uint8_t vel)
{
    ld_sample_t sm;
    const int i = slot(name);
    if (i < 0 || !ld_table_get((unsigned)i, &sm)) return;
    ld_trigger_note(voice, (uint8_t)i, sm.root_note, vel);
}

void drum_kit_play(int which)
{
    if (!ld_table_count()) { puts("kit: none loaded -- 'k' builds one, or"
                                  " tools/kitloader.py sends a real one"); return; }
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
    ld_sample_t sm;
    /* The longest voice in whatever kit is loaded: the most to measure
       against, and the least sensitive to a millisecond either way. */
    int i, best = -1; unsigned best_pg = 0;
    for (i = 0; i < ld_table_count(); i++)
        if (ld_table_get((unsigned)i, &sm) && sm.n_pages > best_pg)
            { best = i; best_pg = sm.n_pages; }
    if (best < 0) { puts("kit: none loaded"); return; }
    ld_table_get((unsigned)best, &sm);

    ld_set_voices(8);
    ld_stop_all();
    ld_trigger_note(0, (uint8_t)best, sm.root_note, 200);
    st       = D_TIME;
    t_expect = (uint32_t)sm.n_pages * LD_PAGE_BYTES * 1000u / sm.native_rate;
    t_start  = to_ms_since_boot(get_absolute_time());
    printf("kit: timing '%s' at its root note -- %u pages at %u Hz "
           "should be %u ms\n", ld_table_name((unsigned)best),
           sm.n_pages, sm.native_rate, (unsigned)t_expect);
}

void drum_kit_tick(void)
{
    uint32_t now;

    if (st == D_IDLE) return;

    if (st == D_TIME) {
        if (ld_active_voices()) return;
        { const uint32_t ms  = to_ms_since_boot(get_absolute_time()) - t_start;
          const uint32_t exp = t_expect;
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
        /* 125 ms a step: sixteenths at 120 bpm. Voices are addressed by name
           through the table, so this plays whatever kit is loaded -- the
           synthesised one or the Boss DR-660 -- without knowing its layout. */
        const uint32_t b = step & 15u;
        if (b % 4 == 0)              hit("bd",     0, 255);
        if (b % 8 == 4)              hit("snare",  1, 230);
        if (b % 2 == 0 && b % 8 != 6) hit("hhcl",  2, 150);
        if (b % 8 == 6)              hit("hhop",   2, 200);
        if (b == 14)                 hit("midtom", 3, 210);
        if (step == 0 || step == 32) hit("crash",  4, 255);
        if (step == 48)              hit("clap",   5, 230);
        next_ms += 125;
        if (++step >= 64) { st = D_IDLE; puts("kit: done"); }
        return;
    }

    ld_trigger_note((unsigned)(step % 8u), 0, scale[step % 8u], 200);
    next_ms += 300;
    if (++step >= sizeof scale) { st = D_IDLE; puts("kit: done"); }
}

/*  Receive a kit over USB: "KIT", then a count, then one descriptor per
 *  sample, then the data in the same order.
 *
 *      'K' 'I' 'T'  n
 *      n x { name[8], start_page, n_pages, rate_lo, rate_hi, root_note }
 *      then, per sample in order, n_pages * 512 bytes
 *
 *  Spelled out for the same reason the ROM loader is: it is destructive, and
 *  everything after it is read here in the main loop, which also services the
 *  CPC bus and refills the audio buffers. A stray 'K' should not start a
 *  transfer that waits for data nobody is sending.
 *
 *  Data is taken in whole flash sectors so the store commits once per sector
 *  rather than once per sample -- ld_store_write() flushes on every call, and
 *  a careless caller can erase the same sector a dozen times over.
 */
void drum_kit_receive(void)
{
    static uint8_t  buf[FLASH_SECTOR_SIZE];
    static ld_sample_t s[LD_MAX_SAMPLES];
    static char     nm[LD_MAX_SAMPLES][9];
    int n, i, k;
    uint32_t total = 0, done = 0, fill = 0, off;

    if (getchar_timeout_us(1000000) != 'I' ||
        getchar_timeout_us(1000000) != 'T') {
        puts("kit: spell it -- KIT<count><descriptors><data>");
        return;
    }
    n = getchar_timeout_us(1000000);
    if (n < 1 || n > (int)LD_MAX_SAMPLES) { puts("kit: bad count"); return; }

    for (i = 0; i < n; i++) {
        int b[13];
        for (k = 0; k < 13; k++) {
            b[k] = getchar_timeout_us(1000000);
            if (b[k] < 0) { puts("kit: short descriptor"); return; }
        }
        for (k = 0; k < 8; k++) nm[i][k] = (char)b[k];
        nm[i][8] = 0;
        s[i].start_page  = (uint8_t)b[8];
        s[i].n_pages     = (uint8_t)b[9];
        s[i].native_rate = (uint16_t)(b[10] | (b[11] << 8));
        s[i].root_note   = (uint8_t)b[12];
        total += (uint32_t)s[i].n_pages * LD_PAGE_BYTES;
    }
    printf("kit: %d samples, %u bytes -- the CPC must be idle\n",
           n, (unsigned)total);

    off = (uint32_t)s[0].start_page * LD_PAGE_BYTES;
    while (done < total) {
        const int c = getchar_timeout_us(2000000);
        if (c < 0) { printf("kit: stalled after %u of %u bytes\n",
                            (unsigned)done, (unsigned)total); return; }
        buf[fill++] = (uint8_t)c;
        done++;
        if (fill == sizeof buf || done == total) {
            ld_store_write(off, buf, fill);
            off += fill; fill = 0;
        }
    }

    for (i = 0; i < n; i++) ld_table_set((unsigned)i, &s[i], nm[i]);
    ld_table_save();

    /* So a pattern can be played without a build first. */
    n_kick = s[0].n_pages;
    n_tone = ld_table_count() ? s[n - 1].n_pages : 0;

    printf("kit: stored and the table saved -- %d entries\n", ld_table_count());
    for (i = 0; i < n; i++)
        printf("  %2d %-8s page %3u + %3u  %5u Hz  root %u\n", i,
               ld_table_name((unsigned)i), s[i].start_page, s[i].n_pages,
               s[i].native_rate, s[i].root_note);
}

/* Play table entry `i` at its root note, so a received kit can be auditioned
   by name without knowing any page numbers. */
void drum_kit_hit(unsigned i)
{
    ld_sample_t s;
    if (!ld_table_get(i, &s)) { printf("kit: slot %u is empty\n", i); return; }
    ld_set_voices(8);
    ld_trigger_note(i % LD_MAX_VOICES, (uint8_t)i, s.root_note, 220);
    printf("kit: %u %s\n", i, ld_table_name(i));
}
