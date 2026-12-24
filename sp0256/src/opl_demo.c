/*  opl_demo.c -- Pachelbel's Canon for bass, electric piano, bells and drums.
 *  LambdaSpeak 4, GPL-3. The music is from about 1690; the arrangement and the
 *  instruments were written for this file.
 *
 *  It goes through opl_bus_write(), the same entry the bus interrupt uses, so
 *  it tests the port decode, the queue, both cores and the mixer: everything
 *  but catching the write on the CPC's bus. */
#include "opl_demo.h"
#include "opl_dev.h"

static uint32_t t_now;
static void wr(unsigned reg, uint8_t v)
{
    const uint16_t p = reg & 0x100u ? 0xFFC6u : 0xFFC4u;
    opl_bus_write(p, (uint8_t)reg, t_now);
    opl_bus_write((uint16_t)(p + 1u), v, t_now);
}

/*  modulator then carrier: &20, &40, &60, &80, &E0; then &C0 */
typedef struct { uint8_t m[5], c[5], fb; } voice_t;
static const voice_t bass  = { { 0x21, 0x14, 0xF4, 0x45, 0 }, { 0x21, 0x02, 0xF3, 0x26, 0 }, 0x08 };
static const voice_t piano = { { 0x01, 0x1D, 0xF2, 0x74, 0 }, { 0x01, 0x0C, 0xF3, 0x54, 0 }, 0x06 };
static const voice_t bell  = { { 0x07, 0x1A, 0xF3, 0x53, 0 }, { 0x01, 0x05, 0xF2, 0x44, 0 }, 0x00 };
static const voice_t pad   = { { 0x61, 0x1C, 0x62, 0x14, 0 }, { 0x61, 0x10, 0x52, 0x16, 0 }, 0x0C };

static const uint8_t op1[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static void patch(unsigned ch, const voice_t *v)
{
    static const uint8_t base[5] = { 0x20, 0x40, 0x60, 0x80, 0xE0 };
    const unsigned b = ch > 8 ? 0x100u : 0u, c = ch % 9u;
    for (unsigned i = 0; i < 5; i++) {
        wr(b + base[i] + op1[c], v->m[i]);
        wr(b + base[i] + op1[c] + 3u, v->c[i]);
    }
    wr(b + 0xC0u + c, (uint8_t)(v->fb | 0x30u));
}
/*  F-numbers of C to B in block 4, for the 49716 Hz chip: middle C up. */
static const uint16_t fnum[12] = { 345, 365, 387, 410, 435, 460, 488, 517, 547, 580, 615, 651 };
static uint8_t kb[18];
static void off(unsigned ch) { kb[ch] &= 0x1Fu; wr((ch > 8 ? 0x100u : 0u) + 0xB0u + ch % 9u, kb[ch]); }
static void on(unsigned ch, unsigned midi)
{
    const unsigned b = ch > 8 ? 0x100u : 0u, c = ch % 9u, f = fnum[midi % 12u];
    if (kb[ch] & 0x20u) off(ch);
    wr(b + 0xA0u + c, (uint8_t)f);
    kb[ch] = (uint8_t)(0x20u | ((midi / 12u - 1u) << 2) | (f >> 8));
    wr(b + 0xB0u + c, kb[ch]);
}

/*  D  A  Bm F#m G  D  G  A : root, then the chord */
static const uint8_t root[8]     = { 38, 33, 35, 30, 31, 38, 31, 33 };
static const uint8_t chord[8][3] = { { 62, 66, 69 }, { 61, 64, 69 }, { 62, 66, 71 }, { 61, 66, 69 },
                                     { 62, 67, 71 }, { 62, 66, 69 }, { 62, 67, 71 }, { 61, 64, 69 } };
/*  Four rounds of 32 half-beats; 0 holds. */
static const uint8_t tune[4][32] = {
    { 0 },
    { 78, 0, 0, 0, 76, 0, 0, 0, 74, 0, 0, 0, 73, 0, 0, 0, 71, 0, 0, 0, 69, 0, 0, 0, 71, 0, 0, 0, 73, 0, 0, 0 },
    { 74, 0, 78, 0, 81, 0, 79, 0, 78, 0, 74, 0, 78, 0, 76, 0, 74, 0, 71, 0, 74, 0, 81, 0, 79, 0, 83, 0, 81, 0, 79, 0 },
    { 81, 78, 79, 81, 78, 79, 81, 69, 71, 73, 74, 76, 78, 79, 78, 74, 76, 78, 66, 67, 69, 71, 69, 67, 69, 74, 73, 74, 71, 74, 73, 71 },
};
#define HALF_BEAT_US 300000u
static uint32_t next_us;
static unsigned step_n;
static bool     live;

static void start_chip(void)
{
    opl_bus_reset(t_now);
    wr(0x105, 1); wr(0x104, 0); wr(0x01, 0x20); wr(0x08, 0);
    for (unsigned i = 0; i < 18; i++) kb[i] = 0;
}

void opl_demo_start(uint32_t now)
{
    t_now = now;
    start_chip();
    patch(0, &bass); patch(1, &piano); patch(2, &piano); patch(3, &piano);
    patch(4, &bell); patch(5, &bell);
    patch(9, &pad); patch(10, &pad); patch(11, &pad);
    /*  the drum set: bass drum on channel 6, hi-hat and snare on 7, tom and cymbal on 8 */
    static const uint8_t drum[][2] = {
        { 0x30, 0x00 }, { 0x50, 0x0B }, { 0x70, 0xA8 }, { 0x90, 0x4C }, { 0x33, 0x00 }, { 0x53, 0x00 }, { 0x73, 0xD6 }, { 0x93, 0x4F },
        { 0x31, 0x01 }, { 0x51, 0x14 }, { 0x71, 0xF7 }, { 0x91, 0xB5 }, { 0x34, 0x01 }, { 0x54, 0x08 }, { 0x74, 0xF7 }, { 0x94, 0xB5 },
        { 0x32, 0x05 }, { 0x52, 0x08 }, { 0x72, 0xF7 }, { 0x92, 0xB5 }, { 0x35, 0x01 }, { 0x55, 0x10 }, { 0x75, 0xF5 }, { 0x95, 0xB5 },
        { 0xC6, 0x30 }, { 0xC7, 0x30 }, { 0xC8, 0x30 }, { 0xA6, 0x00 }, { 0xB6, 0x0A }, { 0xA7, 0x50 }, { 0xB7, 0x09 }, { 0xA8, 0xC0 },
        { 0xB8, 0x05 }, { 0xBD, 0x20 } };
    for (unsigned i = 0; i < sizeof drum / sizeof *drum; i++) wr(drum[i][0], drum[i][1]);
    step_n = 0;
    next_us = now;
    live = true;
}

void opl_demo_stop(uint32_t now)
{
    if (!live) return;
    live = false;
    opl_bus_reset(now);
}

bool opl_demo_tick(uint32_t now)
{
    if (!live) return false;
    if ((int32_t)(now - next_us) < 0) return true;
    t_now = next_us;                    /* the beat, not when we came round */
    next_us += HALF_BEAT_US;
    const unsigned round = step_n / 32u, s = step_n % 32u, bar = s / 4u, q = s % 4u;
    if (round >= 4u) {
        if (step_n == 128u) {           /* the last chord, on D */
            on(0, 38); for (unsigned i = 0; i < 3; i++) { on(1 + i, chord[0][i]); off(9 + i); }
            on(4, 86); wr(0xBD, 0x20); wr(0xBD, 0x22);
        }
        if (step_n >= 138u) { opl_demo_stop(now); return false; }
        step_n++;
        return true;
    }
    if (q == 0) { on(0, root[bar]); for (unsigned i = 0; i < 3; i++) if (round != 1u) on(9 + i, chord[bar][i] - (round == 0u ? 0u : 12u)); }
    if (q == 2) on(0, root[bar] + (round > 1u ? 12u : 0u));
    if (round) on(1 + s % 3u, chord[bar][(q * 2u) % 3u] + (q == 3u ? 12u : 0u));
    const uint8_t n = tune[round][s];
    if (n) on(4 + (step_n & 1u), n);
    if (round >= 2u) {
        uint8_t d = 0x01;                               /* hi-hat */
        if (q == 0) d |= 0x10;                          /* bass drum */
        if (q == 2) d |= 0x08;                          /* snare */
        if (round == 3u && s == 31u) d |= 0x04;         /* tom */
        if (round == 3u && s == 0u)  d |= 0x02;         /* cymbal */
        wr(0xBD, 0x20); wr(0xBD, (uint8_t)(0x20u | d));
    }
    step_n++;
    return true;
}

void opl_demo_load(uint32_t now)
{
    live = false;
    t_now = now;
    start_chip();
    static const voice_t v = { { 0xE1, 0x1C, 0xF0, 0x0F, 0 }, { 0xE1, 0x14, 0xF0, 0x0F, 0 }, 0x06 };
    for (unsigned ch = 0; ch < 18; ch++) { patch(ch, &v); on(ch, 40u + 3u * ch); }
}
