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
#include "pico/audio_pwm.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"

/* pico_audio_pwm's PIO program assumes a 48 MHz PIO clock and the library
   never sets a divider, so the core must run at 96 MHz and the state machine
   be divided by exactly two. main() sets the system clock; this sets the
   divider, which audio_pwm_setup() resets to 1.0 on its way out. */
#define PWM_PIO_CLOCK_HZ 48000000u
#define AUDIO_PIO (PICO_AUDIO_PWM_PIO ? pio1 : pio0)

#define MAX_LINE_LEN        256u
#define LINE_QUEUE_DEPTH      8u
#define AUDIO_SAMPLE_RATE 11025u
#define AUDIO_BUFFER_SAMPLES 71u

typedef struct { char text[MAX_LINE_LEN]; } tts_line_t;

static queue_t line_queue;
static struct audio_buffer_pool *audio_pool;
static volatile bool stop_requested;
static volatile bool speaking;

static struct audio_buffer_pool *init_audio(void)
{
    static audio_format_t fmt = {
        .format = AUDIO_BUFFER_FORMAT_PCM_S16,
        .sample_freq = AUDIO_SAMPLE_RATE,
        .channel_count = 1,
    };
    static struct audio_buffer_format producer_fmt = { .format = &fmt, .sample_stride = 2 };

    struct audio_buffer_pool *pool =
        audio_new_producer_pool(&producer_fmt, 3, AUDIO_BUFFER_SAMPLES);
    if (!pool) panic("no audio producer pool");

    struct audio_pwm_channel_config cfg = default_mono_channel_config;
    cfg.core.base_pin = DECTALK_PWM_GPIO;
    if (!audio_pwm_setup(&fmt, -1, &cfg)) panic("no PWM audio");
    pio_sm_set_clkdiv(AUDIO_PIO, PICO_AUDIO_PWM_MONO_PIO_SM,
                      (float)clock_get_hz(clk_sys) / (float)PWM_PIO_CLOCK_HZ);

    if (!audio_pwm_default_connect(pool, false)) panic("PWM connect failed");
    audio_pwm_set_enabled(true);
    return pool;
}

static short *write_wav(short *samples, long length, int phoneme)
{
    (void)phoneme;
    struct audio_buffer *buf = NULL;
    while ((buf = take_audio_buffer(audio_pool, false)) == NULL) {
        if (stop_requested) { TextToSpeechReset(); return samples; }
        tight_loop_contents();
    }
    if (stop_requested) {
        give_audio_buffer(audio_pool, buf);
        TextToSpeechReset();
        return samples;
    }
    if (length > (long)AUDIO_BUFFER_SAMPLES) length = AUDIO_BUFFER_SAMPLES;
    memcpy(buf->buffer->bytes, samples, (size_t)length * sizeof(short));
    buf->sample_count = (uint32_t)length;
    give_audio_buffer(audio_pool, buf);
    return samples;
}

static void core1_tts_task(void)
{
    audio_pool = init_audio();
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
