/* LambdaSpeak 4, GPL-3. */
#include <stdio.h>
#include "audio_mix.h"
#include "pwm_shape.h"
#include "lambdadrum.h"
#include "playcity.h"
#include "opl_dev.h"
#include "ls4_leds.h"
#include "sp0256_speak.h"
#include "sp0256_resample.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"

#define BUF_SAMPLES 256                 /* 11.6 ms per buffer at 22050 Hz */
#define DECTALK_RING 2048               /* power of two, ~186 ms at 11025 */
#define DECTALK_INC ((uint32_t)(((uint64_t)DECTALK_NATIVE_RATE << 16) \
                                / AUDIO_MIX_RATE))

/* 10000 / 11025 in 16.16: how far the SP0256 source advances per output
   sample. Under 1.0, so some output samples reuse the source sample. */
#define SP0256_INC ((uint32_t)(((uint64_t)SP0256_SAMPLE_RATE << 16) / AUDIO_MIX_RATE))

/* How fast the SP0256's own samples are played back, which is a property of
 * the crystal the host card used rather than of the chip.
 *
 *     3.12 MHz / 2 / 156 = 10000 samples a second   -- the usual part
 *     4.00 MHz / 2 / 156 = 12820                    -- DK'tronics
 *
 * DK'tronics clocked theirs at 4 MHz, which is 28% faster, and it is
 * audible: the |SAY RSX out of DKSPEECH.ROM came out about thirty per cent
 * too slow against the real thing. Arguably 3.12 MHz sounds better, but
 * sounding like the hardware the software was written for matters more. */
static volatile uint32_t sp_inc = SP0256_INC;

void audio_mix_set_sp0256_hz(unsigned hz)
{
    if (!hz) hz = SP0256_SAMPLE_RATE;
    sp_inc = (uint32_t)(((uint64_t)hz << 16) / AUDIO_MIX_RATE);
}

/* Each sample is PWM_SUBS duties by now; see pwm_shape.h. */
#define BUF_DUTIES  (BUF_SAMPLES * PWM_SUBS)
static uint16_t buf[2][BUF_DUTIES];
static pwm_shape_t shape;
static int dma_a, dma_b;
static uint audio_slice, audio_chan, pace_slice;
static volatile int free_buf = -1;
static volatile bool started, direct;

/* DECtalk ring: written by core 1, read by core 0. Single producer, single
   consumer, so the two indices never need a lock. */
static int16_t  dring[DECTALK_RING];
static volatile uint32_t dr_head, dr_tail;

/* SP0256 resampler state. */
static sp0256_rs_t sp_rs;

/* Buffers the main loop never got round to refilling. free_buf still being
   set when the next buffer completes means audio_mix_fill() did not claim
   the last one in time, so the DMA has just replayed 11.6 ms of stale
   samples. A handful at start-up is nothing; a steady count is the loop
   losing to something -- and it sounds like speech gone faint and gritty,
   because that is what a repeated buffer is. */
static volatile uint32_t underruns, buffers;

static void __isr dma_handler(void)
{
    if (dma_hw->ints0 & (1u << dma_a)) {
        dma_hw->ints0 = 1u << dma_a;
        dma_channel_set_read_addr(dma_a, buf[0], false);
        if (free_buf >= 0) underruns++;
        buffers++;
        free_buf = 0;
    }
    if (dma_hw->ints0 & (1u << dma_b)) {
        dma_hw->ints0 = 1u << dma_b;
        dma_channel_set_read_addr(dma_b, buf[1], false);
        if (free_buf >= 0) underruns++;
        buffers++;
        free_buf = 1;
    }
}

/*  The PWM's clocks are whole multiples of each other, which is the point: 2 x
 *  PWM_LEVELS clocks a period, PWM_HOLD periods a duty, PWM_SUBS duties a
 *  sample. At 150 MHz that is a 595 kHz carrier and 22046 samples a second,
 *  0.02% under AUDIO_MIX_RATE -- a third of a cent. */
#define PWM_PERIOD   (2u * PWM_LEVELS)
#define DUTY_CLOCKS  (PWM_PERIOD * PWM_HOLD)
#define REAL_RATE    (SYS_CLK_HZ / (DUTY_CLOCKS * PWM_SUBS))
_Static_assert(REAL_RATE > AUDIO_MIX_RATE - 22 && REAL_RATE < AUDIO_MIX_RATE + 22,
               "another clk_sys: choose PWM_LEVELS again (even), or the pitch is off");

/*  The mixer's PWM: centred pulses, and a second slice, on no pin, that asks
 *  the DMA for the next duty every PWM_HOLD periods. It starts half a period
 *  in, so a duty is always written in the middle of a period, as far as it can
 *  be from the instant the PWM takes it. The DMA timer that used to pace this
 *  drifted across that instant, and every sample's length with it. */
static void pwm_for_mixer(void)
{
    pwm_set_enabled(audio_slice, false);
    pwm_set_enabled(pace_slice, false);
    pwm_set_phase_correct(audio_slice, true);
    pwm_set_wrap(audio_slice, PWM_LEVELS - 1);
    pwm_set_chan_level(audio_slice, audio_chan, PWM_MID);
    pwm_set_counter(audio_slice, 0);
    pwm_set_wrap(pace_slice, DUTY_CLOCKS - 1);
    pwm_set_counter(pace_slice, PWM_PERIOD / 2);
    hw_set_bits(&pwm_hw->en, (1u << audio_slice) | (1u << pace_slice));
}

/*  Amdrum's: 8 bits, because the CPC's byte IS the duty and the bus ISR
 *  stores it as it comes. */
static void pwm_for_amdrum(void)
{
    pwm_set_enabled(audio_slice, false);
    pwm_set_phase_correct(audio_slice, false);
    pwm_set_wrap(audio_slice, 255);
    pwm_set_chan_level(audio_slice, audio_chan, 128);
    pwm_set_counter(audio_slice, 0);
    pwm_set_enabled(audio_slice, true);
}

void audio_mix_init(unsigned gpio)
{
    playcity_init(AUDIO_MIX_RATE);   /* silent until something writes it */
    opl_dev_init();                  /* likewise */
    gpio_set_function(gpio, GPIO_FUNC_PWM);
    audio_slice = pwm_gpio_to_slice_num(gpio);
    audio_chan  = pwm_gpio_to_channel(gpio);

    pace_slice  = audio_slice + 1u;      /* GP34/35's, neither of them a PWM pin here */
    pwm_for_mixer();

    for (int b = 0; b < 2; b++)
        for (int i = 0; i < BUF_DUTIES; i++) buf[b][i] = PWM_MID;

    dma_a = dma_claim_unused_channel(true);
    dma_b = dma_claim_unused_channel(true);

    volatile void *dest = audio_chan == PWM_CHAN_A
        ? (volatile void *)&pwm_hw->slice[audio_slice].cc
        : (volatile void *)((uint8_t *)&pwm_hw->slice[audio_slice].cc + 2);

    /*  The same address, for the bus write ISR to use directly.
     *
     *  Amdrum has to set the duty at the instant of the CPC's write, and the
     *  ISR cannot make a cross-unit call to do it -- that goes through a
     *  veneer in flash, which is what this card spends its time avoiding.
     *  So the pointer is published instead and the ISR stores through it,
     *  exactly as the DMA does. */
    audio_mix_cc16 = (volatile uint16_t *)dest;

    for (int i = 0; i < 2; i++) {
        int ch    = i ? dma_b : dma_a;
        int other = i ? dma_a : dma_b;
        dma_channel_config c = dma_channel_get_default_config(ch);
        channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
        channel_config_set_read_increment(&c, true);
        channel_config_set_write_increment(&c, false);
        channel_config_set_dreq(&c, pwm_get_dreq(pace_slice));
        channel_config_set_chain_to(&c, other);
        dma_channel_configure(ch, &c, dest, buf[i], BUF_DUTIES, false);
        dma_channel_set_irq0_enabled(ch, true);
    }

    irq_set_exclusive_handler(DMA_IRQ_0, dma_handler);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(dma_a);
    started = true;
}

void audio_mix_push_dectalk(const int16_t *samples, int n)
{
    for (int i = 0; i < n; i++) {
        uint32_t next = (dr_head + 1u) & (DECTALK_RING - 1u);
        while (next == dr_tail) opl_service(time_us_32());  /* full: let it drain,
                                    and make the OPL3's sound meanwhile */
        dring[dr_head] = samples[i];
        dr_head = next;
    }
}

void audio_mix_flush_dectalk(void) { dr_tail = dr_head; }

/* How many samples the ring will take right now.
 *
 * audio_mix_push_dectalk blocks when it is full, which is right for core 1
 * -- it has nothing else to do and the stall paces it against playback. It
 * is fatal on core 0: the thing that drains this ring is audio_mix_fill(),
 * called from the same main loop, so blocking here means the ring can never
 * empty and the DMA replays its last buffer for ever. Anything pushing from
 * core 0 asks first. */
int audio_mix_dectalk_space(void)
{
    return (int)((dr_tail - dr_head - 1u) & (DECTALK_RING - 1u));
}

/*  The boot duet's clock: DECtalk samples the MIXER has taken, which is the
 *  one place DECtalk and PlayCity meet. Wall-clock time from when the text
 *  was queued would be wrong by however long DECtalk took to start and the
 *  ring held -- tens of milliseconds, never the same twice. Counting here
 *  puts the two voices in the same output buffer to within a fill chunk,
 *  under a millisecond.
 *
 *  The onset is the first sample louder than DUET_ONSET after arming: the
 *  native renderer puts that 28 ms into the sung line, and greet.c's
 *  timings are measured from it. */
#define DUET_ONSET 1024
static volatile uint32_t dt_played, duet_onset;
static volatile uint8_t  duet_armed, duet_latched, duet_duck;

static int16_t __not_in_flash_func(dectalk_pop_raw)(void)
{
    if (dr_tail == dr_head) return 0;
    int16_t v = dring[dr_tail];
    dr_tail = (dr_tail + 1u) & (DECTALK_RING - 1u);
    dt_played++;
    if (duet_armed && (v > DUET_ONSET || v < -DUET_ONSET)) {
        duet_onset   = dt_played;
        duet_latched = 1;
        duet_armed   = 0;
    }
    return v;
}

void audio_mix_duet_arm(void)
{
    duet_latched = 0;
    duet_armed   = 1;
    duet_duck    = 1;
}

/*  Milliseconds of DECtalk played since the onset, or -1 if it has not come. */
int32_t audio_mix_duet_ms(void)
{
    if (!duet_latched) return -1;
    return (int32_t)(((dt_played - duet_onset) * 1000u) / 11025u);
}

void audio_mix_duet_end(void)
{
    duet_armed = 0;
    duet_duck  = 0;
}

/* DECtalk still arrives at 11025 and is interpolated up, using the same
   accumulator the SP0256 uses. At exactly 2:1 this is a half-sample average
   on every other output, which is as gentle as upsampling gets. */
static sp0256_rs_t dt_rs;

static inline int16_t dectalk_pop(void)
{
    return sp0256_rs_next(&dt_rs, DECTALK_INC, dectalk_pop_raw);
}

/* One output sample of SP0256, interpolated from its 10 kHz stream. */
static inline int16_t sp0256_pop(void)
{
    return sp0256_rs_next(&sp_rs, sp_inc, sp0256_speak_next_sample);
}

/* Filled in bounded chunks rather than a whole buffer at a time. A 256-sample
   buffer is about 85 us of work, and the main loop cannot service the CPC bus
   while it runs -- long enough for a Z80 read loop to come round several
   times and find nothing queued.

   16 samples is roughly 5 us. The number to beat is the CPC's fastest
   practical read loop, which is `in a,(c)` with a counter in another
   register -- 41 T-states, about 10.25 us at 4 MHz. (Not INIR: on a CPC the
   device is selected by the *high* address byte, which INIR uses as its
   counter, so the port moves every iteration.) A 32-sample chunk came out
   at 10.7 us, close enough to that read period to lose a byte; half of it
   is comfortably clear.

   PLAYCITY MOVES THAT NUMBER, and this is not theory: measured on the card,
   `main loop` went from 9.88 us idle to 13.10 us with one chord sounding --
   past the read period, so reads starve and the Z80 is handed nonsense.
   PCDTALK.BAS crashed the CPC outright the first time and came back as slow
   stuttering speech with no music the second. Six channels per sample is
   simply more work than the chunk was sized for, so when PlayCity is
   contributing the chunk halves and the pass stays inside the budget.

   WHAT DECIDES WHETHER IT MATTERS is whether the CPC is fetching from the
   card. The Arkos PlayCity player disables the upper ROM and runs from RAM:
   measured at 13.55 us a pass with the tune playing, 45504 matched writes,
   2724 ROM reads of which the last was 31 seconds earlier, and ZERO starved
   reads -- it sounded perfect. BASIC with this ROM banked in fetches from
   the card on every instruction, so the same 13 us starves a read and the
   Z80 executes nonsense. A machine-code player gets away with what BASIC
   cannot, which is why the first card-side success and the first card-side
   crash happened within minutes of each other. */
/*  Halved on 2026-12-23, from 16 and 8: shaping a sample's nine duties costs
 *  about what mixing it does, so this keeps a pass as long as it was. The loop
 *  comes round far more often than the 2756 or 5512 times a second this needs. */
#define FILL_CHUNK    8
#define FILL_CHUNK_PC 4

static int     fill_buf = -1;     /* buffer under construction, -1 if none */
static int     fill_pos;
static int32_t fill_peak;

bool audio_mix_needs_fill(void)
{
    return started && !direct && (fill_buf >= 0 || free_buf >= 0);
}

/* What is each source actually producing right now?
 *
 * audio_mix_fill sums all four of them and clips, so one source sitting on a
 * noise floor both adds its own hiss AND eats the headroom the others need
 * -- which presents as speech that is faint and noisy at the same time,
 * with nothing wrong in the speech path at all. Measuring them separately
 * is the only way to tell which one it is. Costs a few hundred samples of
 * whatever is playing, so it is a diagnostic, not a monitor.
 *
 * PlayCity belongs here for a sharper reason than the others: it is the one
 * source the CPC can start WITHOUT the card being told, since it answers
 * &F8xx whatever mode the card is in. So music under speech is the one
 * combination that can appear unannounced, and on the host each of these
 * sources peaks near full scale on its own -- speech 32193, drum 32512,
 * ReSeT #10 31581 of 32767. Two at once clip on the loud passages. This is
 * where to look before blaming the speech path. */
void audio_mix_probe(void)
{
    int32_t pd = 0, ps = 0, pl = 0, pc = 0;
    for (int i = 0; i < 2000; i++) {
        int32_t d = dectalk_pop(), sp = sp0256_pop(), l = ld_next_sample();
        int32_t p = playcity_mix();
        if (d  < 0) d  = -d;   if (d  > pd) pd = d;
        if (sp < 0) sp = -sp;  if (sp > ps) ps = sp;
        if (l  < 0) l  = -l;   if (l  > pl) pl = l;
        if (p  < 0) p  = -p;   if (p  > pc) pc = p;
    }
    printf("audio over 2000 samples:  dectalk peak %5ld   sp0256 peak %5ld"
           "   drum peak %5ld   playcity peak %5ld\n",
           (long)pd, (long)ps, (long)pl, (long)pc);
    printf("  buffers played %lu, underruns %lu (%.2f%%)\n",
           (unsigned long)buffers, (unsigned long)underruns,
           buffers ? 100.0 * (double)underruns / (double)buffers : 0.0);
    printf("  dectalk ring: %lu queued   direct mode: %d\n",
           (unsigned long)((dr_head - dr_tail) & (DECTALK_RING - 1u)),
           (int)direct);
}

void __not_in_flash_func(audio_mix_fill)(void)
{
    int b, end;

    if (fill_buf < 0) {
        if (free_buf < 0) return;
        fill_buf  = free_buf;
        free_buf  = -1;
        fill_pos  = 0;
        fill_peak = 0;
    }
    b   = fill_buf;
    end = fill_pos + (playcity_mix_active() ? FILL_CHUNK_PC : FILL_CHUNK);
    if (end > BUF_SAMPLES) end = BUF_SAMPLES;

    for (int i = fill_pos; i < end; i++) {
        /*  Ducked to three quarters during the boot duet: each source was
         *  tuned to play alone and they are summed then clipped, so singing
         *  at 32193 under 6300 of chords would clip on every loud vowel. */
        int32_t d = (int32_t)dectalk_pop();
        if (duet_duck) d = (d * 3) >> 2;
        int32_t v = d + (int32_t)sp0256_pop()
                  + (int32_t)ld_next_sample() + (int32_t)playcity_mix()
                  + (int32_t)opl_mix();
        if (v >  32767) v =  32767;
        if (v < -32768) v = -32768;
        pwm_shape(&shape, v, &buf[b][i * PWM_SUBS]);
        fill_peak = (v < 0 ? -v : v) > fill_peak ? (v < 0 ? -v : v) : fill_peak;
    }

    fill_pos = end;
    if (fill_pos < BUF_SAMPLES) return;     /* more chunks to come */
    fill_buf = -1;                          /* this buffer is complete */

    /* The lightshow. One peak per buffer -- 86 a second at 22050 -- which is
       faster than an eye needs and costs a comparison per sample. It runs on
       whatever is playing: LambdaDrum, Amdrum, or speech. LambdaSpeak FS had
       to offer an Amdrum mode with this turned off, because there it meant
       sampling the data bus less often; here the mixer already has the value
       in a register. */
    ls4_leds_level((int16_t)(fill_peak > 32767 ? 32767 : fill_peak));
}

/*  Point a channel's chain at `target`; pointing it at itself disables
    chaining, which is the only safe state to abort it in. al1_ctrl is the
    CTRL alias without the trigger side effect. */
static void chain_to(uint ch, uint target)
{
    io_rw_32 *ctrl = &dma_hw->ch[ch].al1_ctrl;
    *ctrl = (*ctrl & ~DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS)
          | (target << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB);
}

void audio_mix_direct(bool on)
{
    if (on == direct) return;
    direct = on;
    if (on) {
        /*  Break the ping-pong BEFORE aborting, and this is the whole bug.
         *
         *  dma_a chains to dma_b and dma_b back to dma_a. Aborting a channel
         *  that chains triggers the one it chains to, so aborting dma_a
         *  started dma_b, and aborting dma_b could start dma_a again. One of
         *  them was left running, writing mixer samples to the same PWM
         *  compare register that Amdrum writes -- so the CPC's samples were
         *  being overwritten 22050 times a second.
         *
         *  Mike heard it as Amdrum sounding clean after a card reset and
         *  degrading on every subsequent run, because each off-and-on cycle
         *  through this function could leave another trigger pending. */
        chain_to(dma_a, dma_a);
        chain_to(dma_b, dma_b);
        dma_channel_abort(dma_a);
        dma_channel_abort(dma_b);
        while (dma_channel_is_busy(dma_a) || dma_channel_is_busy(dma_b))
            tight_loop_contents();
        dma_hw->ints0 = (1u << dma_a) | (1u << dma_b);   /* drop stale IRQs */
        pwm_for_amdrum();
    } else {
        /*  Put it back exactly as audio_mix_init() left it. An abort leaves
         *  the transfer count partway through and the fill state pointing at
         *  a buffer nobody is going to finish, so neither can be inherited. */
        fill_buf = -1;
        fill_pos = 0;
        free_buf = -1;
        for (int i = 0; i < 2; i++)
            for (int j = 0; j < BUF_DUTIES; j++) buf[i][j] = PWM_MID;
        pwm_for_mixer();
        dma_channel_set_read_addr(dma_a, buf[0], false);
        dma_channel_set_read_addr(dma_b, buf[1], false);
        dma_channel_set_trans_count(dma_a, BUF_DUTIES, false);
        dma_channel_set_trans_count(dma_b, BUF_DUTIES, false);
        chain_to(dma_a, dma_b);
        chain_to(dma_b, dma_a);
        dma_channel_start(dma_a);
    }
}

/*  Published for the bus write ISR; see audio_mix_init(). */
volatile uint16_t *audio_mix_cc16;

void audio_mix_write(uint8_t level)
{
    /*  The duty is NOT set here any more. This runs from the main loop,
     *  draining a queue the ISR filled, so it arrives late and in clumps --
     *  the CPC writes one sample every 66 us or so and this applied them
     *  several at a time whenever the loop came round, which is the CPC's
     *  waveform with its timing taken away. Worse, a stale sample could land
     *  after the ISR had already applied a newer one.
     *
     *  cpc_write_isr() sets the duty at the moment of the write now. What is
     *  left here is the level meter, which wants a human rate anyway: Amdrum
     *  bypasses the mixer, so this is the only thing that feeds it. */
    ls4_leds_level((int16_t)(((int)level - 128) << 8));
}
