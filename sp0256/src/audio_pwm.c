/* LambdaSpeak 4, GPL-3.

   Two DMA channels ping-pong into the PWM compare register, paced by a DMA
   timer rather than by a repeating software timer: at 10 kHz a few microseconds
   of interrupt jitter would be audible as roughness, and the whole point of
   this firmware is to sound exactly like the chip it replaces. */
#include "audio_pwm.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"

#define BUF_SAMPLES 128          /* 12.8 ms per buffer at 10 kHz */

static uint16_t buf[2][BUF_SAMPLES];
static int dma_a, dma_b, pacer;
static uint audio_slice, audio_chan;
static bool direct;
static volatile int free_buf = -1;   /* buffer index waiting to be refilled */
static volatile bool started;

static void __isr dma_handler(void)
{
    if (dma_hw->ints0 & (1u << dma_a)) {
        dma_hw->ints0 = 1u << dma_a;
        dma_channel_set_read_addr(dma_a, buf[0], false);
        free_buf = 0;
    }
    if (dma_hw->ints0 & (1u << dma_b)) {
        dma_hw->ints0 = 1u << dma_b;
        dma_channel_set_read_addr(dma_b, buf[1], false);
        free_buf = 1;
    }
}

void audio_pwm_init(unsigned gpio, uint32_t rate)
{
    gpio_set_function(gpio, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(gpio);
    uint chan  = pwm_gpio_to_channel(gpio);
    audio_slice = slice; audio_chan = chan;

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_wrap(&cfg, 255);          /* 8-bit; ~586 kHz carrier at 150 MHz */
    pwm_init(slice, &cfg, true);
    pwm_set_chan_level(slice, chan, 128);

    for (int b = 0; b < 2; b++)
        for (int i = 0; i < BUF_SAMPLES; i++) buf[b][i] = 128;

    /* DMA pacing timer: sysclk * num/den = sample rate. */
    pacer = dma_claim_unused_timer(true);
    uint32_t den = clock_get_hz(clk_sys) / rate;
    dma_timer_set_fraction(pacer, 1, (uint16_t)den);

    dma_a = dma_claim_unused_channel(true);
    dma_b = dma_claim_unused_channel(true);

    volatile void *dest = chan == PWM_CHAN_A
        ? (volatile void *)&pwm_hw->slice[slice].cc
        : (volatile void *)((uint8_t *)&pwm_hw->slice[slice].cc + 2);

    for (int i = 0; i < 2; i++) {
        int ch    = i ? dma_b : dma_a;
        int other = i ? dma_a : dma_b;
        dma_channel_config c = dma_channel_get_default_config(ch);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
        channel_config_set_read_increment(&c, true);
        channel_config_set_write_increment(&c, false);
        channel_config_set_dreq(&c, dma_get_timer_dreq(pacer));
        channel_config_set_chain_to(&c, other);
        dma_channel_configure(ch, &c, dest, buf[i], BUF_SAMPLES, false);
        dma_channel_set_irq0_enabled(ch, true);
    }

    irq_set_exclusive_handler(DMA_IRQ_0, dma_handler);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(dma_a);
    started = true;
}

bool audio_pwm_needs_fill(void)
{
    return started && !direct && free_buf >= 0;
}

void audio_pwm_direct(bool on)
{
    if (on == direct) return;
    direct = on;
    if (on) {
        dma_channel_abort(dma_a);
        dma_channel_abort(dma_b);
        pwm_set_chan_level(audio_slice, audio_chan, 128);
    } else {
        dma_channel_set_read_addr(dma_a, buf[0], false);
        dma_channel_set_read_addr(dma_b, buf[1], false);
        dma_channel_start(dma_a);
    }
}

void audio_pwm_write(uint8_t level)
{
    pwm_set_chan_level(audio_slice, audio_chan, level);
}

void audio_pwm_fill(int16_t (*next)(void))
{
    int b = free_buf;
    if (b < 0) return;
    free_buf = -1;
    for (int i = 0; i < BUF_SAMPLES; i++) {
        int v = (next() >> 8) + 128;          /* int16 -> 8-bit unsigned */
        buf[b][i] = (uint16_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
}
