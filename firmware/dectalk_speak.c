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
#include "pico/util/queue.h"
#include "audio_mix.h"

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
 *  2048 covers ALLO_MAX with the settings prefix and room over. The queue is
 *  shallower to pay for it: 4 x 2048 is 8 KB against the old 8 x 256 of 2 KB,
 *  and four utterances of this length is already 25 seconds of speech. */
#define MAX_LINE_LEN       2048u
/*  Deep enough for a screen read.
 *
 *  |SPSCREEN sends a window of the CPC's text screen as a run of utterances,
 *  broken at blank rows and at the 200-byte limit of the card's own text
 *  collector. A full MODE 2 screen is 80x25, about a dozen of them, and with
 *  four slots the rest were dropped on the floor: dectalk_say() returns false
 *  when the queue is full and the CPC has no way to find out. Sixteen 2 KB
 *  slots is 32 KB of a 520 KB part, which is a better trade than asking the
 *  Z80 to poll a busy bit -- that means fetching the polling loop from this
 *  card while it speaks, which is the one thing the |SAY crash taught us not
 *  to do. */
#define LINE_QUEUE_DEPTH      16u
#define AUDIO_SAMPLE_RATE 11025u   /* must match DECTALK_NATIVE_RATE */

typedef struct { char text[MAX_LINE_LEN]; } tts_line_t;

static queue_t line_queue;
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
    return samples;
}

static void core1_tts_task(void)
{
    /* Lets core 0 park this core while it writes the LambdaDrum sample store,
       since neither core may run from flash during an erase or program. */
    multicore_lockout_victim_init();

    TextToSpeechInit(write_wav, NULL);
    multicore_fifo_push_blocking(1u);

    tts_line_t line;
    for (;;) {
        while (!queue_try_remove(&line_queue, &line)) {
            stop_requested = false;
            tight_loop_contents();
        }
        speaking = true;
        stop_requested = false;
        TextToSpeechStart(line.text, NULL, WAVE_FORMAT_1M16);
        TextToSpeechSync();
        if (stop_requested) {
            tts_line_t discard;
            while (queue_try_remove(&line_queue, &discard)) { }
        }
        speaking = false;
    }
}

void dectalk_init(void)
{
    queue_init(&line_queue, sizeof(tts_line_t), LINE_QUEUE_DEPTH);
    multicore_launch_core1(core1_tts_task);
    multicore_fifo_pop_blocking();          /* wait until DECtalk is ready */
}

bool dectalk_say(const char *text)
{
    tts_line_t line;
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
    memcpy(line.text, text, n);
    line.text[n]     = '\x0b';              /* DECtalk's flush */
    line.text[n + 1] = '\0';
    return queue_try_add(&line_queue, &line);
}

void dectalk_stop(void) { stop_requested = true; }

bool dectalk_idle(void)
{
    return !speaking && queue_is_empty(&line_queue);
}

/* How many lines are still waiting, not counting the one being spoken. Zero
   while the last one is in progress, which is what greet.c overlaps on. */
unsigned dectalk_queued(void)
{
    return (unsigned)queue_get_level(&line_queue);
}
