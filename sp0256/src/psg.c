/*  AY-3-8910 / YMZ294 sound generator.  LambdaSpeak 4, GPL-3.  See psg.h. */
#include <string.h>
#include "psg.h"
#include "psg_blep.h"

/*  A PlayCity's chips are YMZ294s, whose output falls 1.5 dB for each of the
 *  envelope's 32 steps -- so 3 dB for each of the sixteen volumes, which sit on
 *  the odd ones. Until 2026-12-23 this was the CPC's own AY-3-8910, measured,
 *  whose quiet volumes are up to 6 dB louder. */
static uint16_t vol[32] LS4_HOT_DATA = {
       0,   20,   24,   29,   34,   40,   48,   57,
      68,   81,   96,  114,  135,  161,  191,  227,
     270,  321,  381,  453,  539,  640,  761,  904,
    1075, 1277, 1518, 1804, 2144, 2549, 3029, 3600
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
    /*  Ticks of clock/8 in an output sample, in 16.16 so a 1 MHz part against
     *  22050 Hz does not drift -- worked out here, because it is a 64-bit
     *  division and used to be done for every sample. */
    p->per_sample = (uint32_t)(((uint64_t)(p->clock_hz / 8u) << 16) / p->out_hz);
    p->to_phase   = (uint32_t)(((uint64_t)BLEP_PHASES << 32) / p->per_sample);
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
    psg_set_clock(p, 0);
}

void psg_select(psg_t *p, uint8_t reg) { p->latched = reg & 0x0Fu; }

void psg_write(psg_t *p, uint8_t value)
{
    const uint8_t r = p->latched;
    if (r >= PSG_REGS) return;      /* 14 and 15 do not exist on a YMZ */
    p->reg[r] = value;
    p->dirty  = 1;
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
 *  register restarts it, which is how a tune gets a fresh decay per note.
 *  `n` steps at once, fewer than 32. */
static void LS4_HOT(env_advance)(psg_t *p, uint32_t n)
{
    const uint8_t shape = p->reg[13] & 0x0Fu;
    const uint8_t cont = (uint8_t)(shape & 8u), att = (uint8_t)(shape & 4u);
    const uint8_t alt  = (uint8_t)(shape & 2u), hold = (uint8_t)(shape & 1u);

    if (p->env_hold) return;
    n += p->env_step;
    p->env_step = (uint8_t)(n & 31u);
    if (n < 32u) return;

    if (!cont || hold) {
        /*  The four one-shot shapes rest at nothing. A held one rests where
         *  its ramp ended, or with ALTERNATE at the other end: 11 and 13 stay
         *  LOUD, and went silent here until 2026-12-23. */
        p->env_hold  = 1;
        p->env_level = (uint8_t)((cont && (!att != !alt)) ? 31u : 0u);
        return;
    }
    if (alt) p->reg[13] ^= 4u;      /* flip ATTACK: the ramp turns round */
}

/*  0-31, a row of vol[]. */
static uint32_t LS4_HOT(env_level)(const psg_t *p)
{
    if (p->env_hold) return p->env_level;
    return (p->reg[13] & 4u) ? p->env_step : 31u - p->env_step;
}

/*  Ticks until a counter that toggles at `period` does so: at once when a
 *  register write has just made the period shorter than the count. */
static inline uint32_t due(uint32_t cnt, uint32_t period)
{
    return period > cnt ? period - cnt : 1u;
}

/*  From one event to the next, not tick by tick: between two toggles nothing
 *  changes, and a note has a few hundred ticks between them. */
int16_t LS4_HOT(psg_sample)(psg_t *p)
{
    const uint32_t frac = p->tick_acc;
    uint32_t left, t = 0, tp[3], np, ep, es = 1u;
    uint8_t  fast = 0;
    const uint8_t env = (p->reg[8] | p->reg[9] | p->reg[10]) & 0x10u;
    unsigned ch;

    /*  The chip divided down can be slower than the output rate, and then a
     *  sample may own no tick at all: it advances nothing. */
    p->tick_acc += p->per_sample;
    left = p->tick_acc >> 16;
    p->tick_acc &= 0xFFFFu;
    if (left > 4096u) left = 4096u; /* a silly clock cannot stall the mixer */
    const uint32_t ticks = left;

    for (ch = 0; ch < 3; ch++) {
        tp[ch] = tone_period(p, ch);
        /*  Over half the output rate nobody can hear the tone, only its mean:
         *  half. Tunes park a channel up there and play its volume. It also
         *  bounds the work: a tone has at most about one edge a sample. */
        if ((tp[ch] << 16) <= p->per_sample) fast |= (uint8_t)(1u << ch);
    }
    /*  Noise runs at half the tone rate for the same period value, and is a
     *  17-bit LFSR tapped at bits 0 and 3. The envelope ramps
     *  at clock/(256*period), so it steps every `period` ticks -- until
     *  2026-12-23 it took 32 times that, and a drum's decay hung on as a hiss
     *  or a hum. A period of under four ticks takes several steps at a time,
     *  to bound the work; that is a ramp of over 2 kHz. */
    np = (uint32_t)(p->reg[6] & 0x1Fu);
    np = (np ? np : 1u) * 2u;
    ep = (uint32_t)p->reg[11] | ((uint32_t)p->reg[12] << 8);
    ep = ep ? ep : 1u;
    if (ep < 4u) { es = 4u / ep; ep *= es; }

    while (left) {
        uint32_t k = due(p->noise_cnt, np), e;
        int32_t  mix = 0;

        if (env && (e = due(p->env_cnt, ep)) < k) k = e;
        for (ch = 0; ch < 3; ch++)
            if (!(fast >> ch & 1u)) {
                e = due(p->tone_cnt[ch], tp[ch]);
                if (e < k) k = e;
            }
        if (p->dirty) k = 1u;       /* a new value is heard from the next tick */
        if (k > left) {             /* nothing more in this sample */
            for (ch = 0; ch < 3; ch++)
                if (!(fast >> ch & 1u)) p->tone_cnt[ch] += left;
            p->noise_cnt += left;
            if (env) p->env_cnt += left;
            break;
        }
        left -= k;
        t    += k;
        p->dirty = 0;

        /*  Tone: toggle at the period, which makes the output frequency
         *  clock/(16*period) -- middle C is 239 on a CPC, and the test checks
         *  exactly that. */
        for (ch = 0; ch < 3; ch++) {
            if (fast >> ch & 1u) continue;
            p->tone_cnt[ch] += k;
            if (p->tone_cnt[ch] >= tp[ch]) {
                p->tone_cnt[ch] = 0;
                p->tone_out[ch] ^= 1u;
            }
        }
        p->noise_cnt += k;
        if (p->noise_cnt >= np) {
            p->noise_cnt = 0;
            p->noise_lfsr = (p->noise_lfsr >> 1)
                          | (((p->noise_lfsr ^ (p->noise_lfsr >> 3)) & 1u) << 16);
            p->noise_out = (uint8_t)(p->noise_lfsr & 1u);
        }
        if (env && (p->env_cnt += k) >= ep) { p->env_cnt = 0; env_advance(p, es); }

        /*  Mix, in halves. Register 7 disables with a 1, which reads backwards
         *  and is what the chip does: bits 0-2 are tone off for A/B/C, 3-5
         *  noise. A channel with neither enabled still outputs its amplitude
         *  as DC -- which is how a tune plays a click. */
        for (ch = 0; ch < 3; ch++) {
            const uint8_t amp = p->reg[8 + ch], off = (uint8_t)(p->reg[7] >> ch);
            int32_t on = 2;
            if (!(off & 1u)) on = (fast >> ch & 1u) ? 1 : 2 * p->tone_out[ch];
            if (!(off & 8u) && !p->noise_out) on = 0;
            if (on) mix += on * (int32_t)vol[(amp & 0x10u) ? env_level(p) : (amp & 15u) ? 2u * (amp & 15u) + 1u : 0u];
        }
        if (mix != p->level) {
            const int32_t d = mix - p->level;
            uint32_t row = (uint32_t)(((uint64_t)((t << 16) - frac) * p->to_phase) >> 32);
            const int16_t *b = blep[row < BLEP_PHASES ? row : BLEP_PHASES - 1u];
            for (unsigned i = 0; i < BLEP_TAPS; i++)
                p->tail[(p->head + i) & (BLEP_TAPS - 1u)] += d * b[i];
            p->level = mix;
        }
    }

    /*  A parked channel still counts, all its toggles at once, so that it comes
     *  back in step with the others, as the chip's does. */
    for (ch = 0; ch < 3; ch++)
        if ((fast >> ch & 1u) && ticks) {
            uint32_t n = p->tone_cnt[ch] + ticks, flips;
            if (p->tone_cnt[ch] >= tp[ch]) n = tp[ch] + ticks - 1u; /* overdue: one tick */
            flips = n / tp[ch];
            p->tone_cnt[ch] = n - flips * tp[ch];
            p->tone_out[ch] ^= (uint8_t)(flips & 1u);
        }

    /*  And so does an envelope that no channel listens to. */
    if (!env && ticks) {
        uint32_t n = p->env_cnt + ticks, steps;
        if (p->env_cnt >= ep) n = ep + ticks - 1u;
        steps = n / ep;
        p->env_cnt = n - steps * ep;
        for (; steps && !p->env_hold; steps--) env_advance(p, es);
    }

    p->sum += p->tail[p->head];
    p->tail[p->head] = 0;
    p->head = (uint8_t)((p->head + 1u) & (BLEP_TAPS - 1u));

    /*  Three channels at full tilt reach 3*3600*3, just inside an int16 -- but
     *  a filtered edge overshoots a little, and may then have to be cut. */
    {
        const int32_t v = (int32_t)(((int64_t)p->sum * 3) >> 16);
        return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}
