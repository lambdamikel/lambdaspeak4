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

#define MAX_LINE_LEN        256u
#define LINE_QUEUE_DEPTH      8u
#define AUDIO_SAMPLE_RATE 11025u   /* must match AUDIO_MIX_RATE */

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
    if (n > MAX_LINE_LEN - 2u) n = MAX_LINE_LEN - 2u;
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
