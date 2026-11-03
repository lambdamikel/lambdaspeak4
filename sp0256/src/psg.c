/*  AY-3-8910 / YMZ294 sound generator.  LambdaSpeak 4, GPL-3.  See psg.h. */
#include <string.h>
#include "psg.h"

/*  The sixteen amplitude steps are logarithmic, about 1.5 dB apart. A linear
 *  ramp here is the classic way to make an AY sound wrong in a manner nobody
 *  can quite name: quiet passages come out far too loud. */
static const uint16_t vol[16] = {
    0,    49,   74,   105,  152,  223,  305,  493,
    609,  953,  1270, 1620, 2054, 2475, 3054, 3600
};

/*  The PSG clock a PlayCity CTC time constant selects. Decoded from Arkos
 *  Tracker's own PsgFrequenciesToYMZFlag table, so these are the real figures
 *  rather than the rounded megahertz quoted on the wiki -- and two entries are
 *  confirmed independently by the card author's own examples:
 *
 *      constant 1 -> 1.00 MHz   "CPC frequency"  (PlayCity_examples/arkos_player)
 *      constant 4 -> 1.75 MHz   "ZX frequency"   (ReSeT #10, the music disc)
 *
 *  These are AY-EQUIVALENT rates: f = clock/(16*period). TotO's comments give
 *  the figure at the YMZ's clock pin, which is twice this, because a YMZ294
 *  halves its input where an AY-3-8910 does not.
 *
 *  Only sixteen constants are tabulated and a larger one folds. Every constant
 *  in this range is a usable audio clock and a bigger one is not, so no real
 *  tune writes outside it -- but a fold is a wrong answer rather than a
 *  refusal, which is worth knowing when a trace looks a semitone odd. */
uint32_t psg_clock_for_index(uint8_t index)
{
    static const uint32_t hz[16] = {
        1990000, 1000000, 1500000, 1670000, 1750000, 1800000, 1830000, 1860000,
        1880000, 1890000, 1900000, 1910000, 1920000, 1920000, 1930000, 1930000
    };
    return hz[index & 0x0Fu];
}

void psg_set_clock(psg_t *p, uint32_t clock_hz)
{
    if (clock_hz) p->clock_hz = clock_hz;
}

void psg_reset(psg_t *p, uint32_t clock_hz, uint32_t out_hz)
{
    memset(p, 0, sizeof *p);
    /*  2 MHz is what a PlayCity powers up at, and the only way to get it
     *  back is a reset -- no clock index selects it. */
    p->clock_hz   = clock_hz ? clock_hz : 2000000u;
    p->out_hz     = out_hz   ? out_hz   : 22050u;
    p->noise_lfsr = 1u;
    p->reg[7]     = 0x3Fu;          /* everything disabled, as at power-up */
}

void psg_select(psg_t *p, uint8_t reg) { p->latched = reg & 0x0Fu; }

void psg_write(psg_t *p, uint8_t value)
{
    const uint8_t r = p->latched;
    if (r >= PSG_REGS) return;      /* 14 and 15 do not exist on a YMZ */
    p->reg[r] = value;
    if (r == 13) {                  /* writing the shape restarts it */
        p->env_step = 0;
        p->env_hold = 0;
        p->env_cnt  = 0;
    }
}

static uint32_t LS4_HOT(tone_period)(const psg_t *p, unsigned ch)
{
    uint32_t v = (uint32_t)p->reg[ch * 2] | ((uint32_t)(p->reg[ch * 2 + 1] & 0x0Fu) << 8);
    return v ? v : 1u;              /* 0 behaves as 1 */
}

/*  The envelope is a 32-step ramp whose shape comes from the low four bits
 *  of register 13: CONTINUE, ATTACK, ALTERNATE and HOLD. Writing the
 *  register restarts it, which is how a tune gets a fresh decay per note. */
static void LS4_HOT(env_advance)(psg_t *p)
{
    const uint8_t shape = p->reg[13] & 0x0Fu;
    const uint8_t cont = (uint8_t)(shape & 8u), att = (uint8_t)(shape & 4u);
    const uint8_t alt  = (uint8_t)(shape & 2u), hold = (uint8_t)(shape & 1u);

    if (p->env_hold) return;
    p->env_step++;
    if (p->env_step < 32u) return;

    p->env_step = 0;
    if (!cont) {                    /* the four one-shot shapes */
        p->env_hold  = 1;
        p->env_level = 0;
        return;
    }
    if (hold) p->env_hold = 1;
    if (alt)  p->reg[13] ^= 4u;     /* flip ATTACK: the ramp turns round */
    (void)att;
}

static uint8_t LS4_HOT(env_level)(const psg_t *p)
{
    const uint8_t shape = p->reg[13] & 0x0Fu;
    const uint8_t att   = (uint8_t)(shape & 4u);
    uint8_t step = p->env_step & 31u;

    if (p->env_hold) {
        /*  Held shapes rest at whichever end they finished on. */
        return p->env_level;
    }
    return att ? (uint8_t)(step >> 1) : (uint8_t)(15u - (step >> 1));
}

int16_t LS4_HOT(psg_sample)(psg_t *p)
{
    /*  Ticks of clock/8 that belong to this output sample, carried in 16.16
     *  so a 1 MHz part against 22050 Hz does not drift. */
    const uint32_t per_sample = (uint32_t)(((uint64_t)(p->clock_hz / 8u) << 16) / p->out_hz);
    uint32_t acc;
    int32_t  sum = 0;
    uint32_t n = 0;

    p->tick_acc += per_sample;
    acc = p->tick_acc >> 16;
    p->tick_acc &= 0xFFFFu;
    if (acc > 4096u) acc = 4096u;   /* a silly clock cannot stall the mixer */

    /*  acc can legitimately be ZERO -- the chip divided down is slower than
     *  the output rate whenever a 1 MHz part is rendered above 125 kHz. The
     *  first version forced a minimum of one tick a sample, which quietly ran
     *  the chip at the SAMPLE rate instead of its own: 2 MHz measured right
     *  and 1 MHz came out a fifth sharp. So a zero-tick sample still gets
     *  mixed, it just does not advance anything. */
    {
        const uint32_t steps = acc ? acc : 1u;
    while (n < steps) {
        unsigned ch;
        uint32_t np;

        if (n < acc) {

        /*  Tone: toggle at the period, which makes the output frequency
         *  clock/(16*period) -- middle C is 239 on a CPC, and the test
         *  checks exactly that. */
        for (ch = 0; ch < 3; ch++) {
            if (++p->tone_cnt[ch] >= tone_period(p, ch)) {
                p->tone_cnt[ch] = 0;
                p->tone_out[ch] ^= 1u;
            }
        }

        /*  Noise runs at half the tone rate for the same period value, and
         *  is a 17-bit LFSR tapped at bits 0 and 3. */
        np = (uint32_t)(p->reg[6] & 0x1Fu);
        if (np == 0) np = 1u;
        if (++p->noise_cnt >= np * 2u) {
            p->noise_cnt = 0;
            p->noise_lfsr = (p->noise_lfsr >> 1)
                          | (((p->noise_lfsr ^ (p->noise_lfsr >> 3)) & 1u) << 16);
            p->noise_out = (uint8_t)(p->noise_lfsr & 1u);
        }

        /*  Envelope steps at clock/(256*period). */
        {
            uint32_t ep = (uint32_t)p->reg[11] | ((uint32_t)p->reg[12] << 8);
            if (ep == 0) ep = 1u;
            if (++p->env_cnt >= ep * 32u) { p->env_cnt = 0; env_advance(p); }
        }
        }                           /* end of "this sample owns a tick" */

        /*  Mix. Register 7 disables with a 1, which reads backwards and is
         *  what the chip does: bits 0-2 are tone off for A/B/C, 3-5 noise. */
        for (ch = 0; ch < 3; ch++) {
            const uint8_t amp    = p->reg[8 + ch];
            const uint8_t tone_e = (uint8_t)(!((p->reg[7] >> ch) & 1u));
            const uint8_t nois_e = (uint8_t)(!((p->reg[7] >> (ch + 3)) & 1u));
            uint8_t level, on;

            /*  A channel with neither source enabled still outputs its
             *  amplitude as DC -- which is how a tune plays a click. */
            on = (uint8_t)((!tone_e || p->tone_out[ch]) &&
                           (!nois_e || p->noise_out));
            if (!tone_e && !nois_e) on = 1u;

            level = (amp & 0x10u) ? env_level(p) : (uint8_t)(amp & 0x0Fu);
            if (on) sum += (int32_t)vol[level];
        }
        n++;
    }
    sum = (int32_t)(sum / (int32_t)steps);
    }

    /*  Three channels at full tilt reach 3*3600, which leaves plenty of
     *  headroom in an int16. */
    return (int16_t)(sum * 3);
}
