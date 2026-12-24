/* DECtalk on core 1, with core 0 left free for the CPC bus.
   LambdaSpeak 4, GPL-3.

   The arrangement follows the Perfect Paul ][ Apple II target, which is the
   proven one: DECtalk pushes 71-sample blocks at 11025 Hz through a callback,
   and lines arrive from core 0 through a queue. */
#include <string.h>
#include <stdbool.h>
#include "dectalk_speak.h"
#include "epsonapi.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "audio_mix.h"
#include "opl_dev.h"

/*  Long enough for a full allophone batch.
 *
 *  This was 256, and dectalk_say() truncates rather than splits, so anything
 *  longer was cut mid-token: a 500-byte "AMSOFT AND JIMSOFT SOFTWARE PROUDLY
 *  PRESENT ROLAND IN SPACE" lost everything past `w<146> er<180>  _` and
 *  DECtalk said "command error in phoneme" where the `<198>` should have
 *  been. The limit had never been reached before, because the allophone
 *  modes emitted bare phonemes at about three characters each; supplying the
 *  chip's durations costs nine, and 200 allophones is the protocol's buffer.
 *
 *  2048 covers ALLO_MAX with the settings prefix and room over. */
#define MAX_LINE_LEN       2048u
/*  The lines waiting to be spoken, end to end: two bytes of length, then the
 *  text. Written by core 0 only, read by core 1 only.
 *
 *  |SPSCREEN is what decides its size. It sends a window of the CPC's text
 *  screen as a run of utterances, broken at blank rows and at the 200-byte
 *  limit of the card's own text collector: a full MODE 2 screen is about a
 *  dozen, and one that does not fit is dropped, because dectalk_say() returns
 *  false and the CPC has no way to find out. This holds sixty of those, or six
 *  of the longest allophone batches, which is over half a minute of speech.
 *
 *  It was sixteen slots of 2 KB, from malloc: 32 KB of a heap of 88, of which
 *  DECtalk itself needs 52. That left 4 KB, and the first feature to want more
 *  hung the card at boot, since the SDK's malloc panics (2026-12-23). */
#define LINE_RING 12288u
#define AUDIO_SAMPLE_RATE 11025u   /* must match DECTALK_NATIVE_RATE */

static char lring[LINE_RING];
static volatile uint32_t l_in, l_out;           /* places in lring; equal: empty */
static volatile uint32_t lines_in, lines_out;

/*  Core 1's line. Not on its stack, which is 2 KB, as big as this. */
static char line[MAX_LINE_LEN];

static uint32_t lring_put(uint32_t at, const char *s, uint32_t n)
{
    while (n--) { lring[at] = *s++; if (++at == LINE_RING) at = 0; }
    return at;
}
static uint32_t lring_get(uint32_t at, char *s, uint32_t n)
{
    while (n--) { *s++ = lring[at]; if (++at == LINE_RING) at = 0; }
    return at;
}

static volatile bool stop_requested;
static volatile bool speaking;

static short *write_wav(short *samples, long length, int phoneme)
{
    (void)phoneme;
    if (stop_requested) {
        audio_mix_flush_dectalk();
        TextToSpeechReset();
        return samples;
    }
    /* Straight into the mixer. The push blocks while the ring is full, which
       is what paces DECtalk -- the same backpressure the old producer pool
       provided, with one less buffering layer. */
    audio_mix_push_dectalk((const int16_t *)samples, (int)length);
    opl_service(time_us_32());
    return samples;
}

/*  Core 1: the next line into `line`, or false. `speaking` goes up before the
 *  line leaves the ring, so dectalk_idle() has no moment in between. */
static bool next_line(void)
{
    if (l_out == l_in) return false;
    __dmb();
    speaking = true;
    uint8_t n[2];
    const uint32_t at = lring_get(l_out, (char *)n, 2);
    const uint32_t end = lring_get(at, line, (uint32_t)n[0] | (uint32_t)n[1] << 8);
    __dmb();
    l_out = end;
    lines_out++;
    return true;
}

/*  Core 1's stack is SCRATCH_X: 2 KB, and 2 KB more that nobody uses below it,
 *  and below that the heap. Painted before the core starts, so that 'M' on the
 *  console can say how deep DECtalk has gone. */
#define PAINT 0xA5A55A5Au
extern uint32_t __StackOneTop, __StackOneBottom, __scratch_x_end__;
static void stack_paint(void)
{
    for (uint32_t *p = &__scratch_x_end__; p < &__StackOneTop; p++) *p = PAINT;
}
void dectalk_stack(unsigned *used, unsigned *room)
{
    const uint32_t *p = &__scratch_x_end__;
    while (p < &__StackOneTop && *p == PAINT) p++;
    *used = (unsigned)((const char *)&__StackOneTop - (const char *)p);
    *room = (unsigned)((const char *)&__StackOneTop - (const char *)&__scratch_x_end__);
}

static void core1_tts_task(void)
{
    /* Lets core 0 park this core while it writes the LambdaDrum sample store,
       since neither core may run from flash during an erase or program. */
    multicore_lockout_victim_init();

    TextToSpeechInit(write_wav, NULL);
    multicore_fifo_push_blocking(1u);

    for (;;) {
        while (!next_line()) {
            stop_requested = false;
            opl_service(time_us_32());      /* the OPL3 has this core while
                                               nothing is being said */
        }
        stop_requested = false;
        TextToSpeechStart(line, NULL, WAVE_FORMAT_1M16);
        TextToSpeechSync();
        if (stop_requested) {
            while (next_line()) { }         /* discard what was waiting */
        }
        speaking = false;
    }
}

void dectalk_init(void)
{
    stack_paint();
    multicore_launch_core1(core1_tts_task);
    multicore_fifo_pop_blocking();          /* wait until DECtalk is ready */
}

bool dectalk_say(const char *text)
{
    size_t n = strlen(text);
    if (n > MAX_LINE_LEN - 2u) {
        /*  Back up to a space so a cut never lands inside a token. DECtalk
         *  does not ignore a malformed one -- it announces it and abandons
         *  the rest of the line -- so a silent truncation here is worse than
         *  a short utterance. Nothing should reach this now, which is the
         *  point: if it does, it should still be speakable. */
        n = MAX_LINE_LEN - 2u;
        while (n && text[n] != ' ') n--;
        if (!n) n = MAX_LINE_LEN - 2u;      /* no space at all; take what fits */
    }
    const uint32_t free = (l_out + LINE_RING - l_in - 1u) % LINE_RING;
    if (free < n + 4u) return false;
    const uint8_t len[2] = { (uint8_t)(n + 2u), (uint8_t)((n + 2u) >> 8) };
    uint32_t at = lring_put(l_in, (const char *)len, 2);
    at = lring_put(at, text, (uint32_t)n);
    at = lring_put(at, "\x0b", 2);          /* DECtalk's flush, and the end */
    __dmb();
    lines_in++;
    l_in = at;
    return true;
}

void dectalk_stop(void) { stop_requested = true; }

bool dectalk_idle(void)
{
    return l_in == l_out && !speaking;
}

/* How many lines are still waiting, not counting the one being spoken. Zero
   while the last one is in progress, which is what greet.c overlaps on. */
unsigned dectalk_queued(void)
{
    return lines_in - lines_out;
}
