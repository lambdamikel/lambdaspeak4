/*  opl3.c -- an OPL3 (YMF262) in software, for the AdLib mode.
 *
 *  FROM ULTRABOOST, by WacKEDmaN: https://github.com/WacKEDmaN/Ultraboost
 *  (firmware/src/opl4.c at c272b2f, 2026-12-24), whose OPL4 this is the FM half
 *  of. Its behaviour follows the YMF278B as ymfm describes it, by Aaron Giles:
 *  https://github.com/aaronsgiles/ymfm . Used with thanks, under their licence,
 *  which covers THIS FILE and opl3.h; the rest of the repository is GPL-3:
 *
 *  BSD 3-Clause License
 *  Copyright (c) 2026, WacKEDmaN
 *  Copyright (c) 2021, Aaron Giles (ymfm)
 *  All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are met:
 *
 *  1. Redistributions of source code must retain the above copyright notice, this
 *     list of conditions and the following disclaimer.
 *
 *  2. Redistributions in binary form must reproduce the above copyright notice,
 *     this list of conditions and the following disclaimer in the documentation
 *     and/or other materials provided with the distribution.
 *
 *  3. Neither the name of the copyright holder nor the names of its
 *     contributors may be used to endorse or promote products derived from
 *     this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 *  DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 *  FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 *  DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 *  SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 *  CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 *  OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *  CHANGED FOR LAMBDASPEAK, 2026-12-23:
 *   - only the FM: the sample channels, the scope and the song player are out;
 *   - made at twice the card's output rate and brought down by a half-band
 *     filter, because at 22 kHz a bright voice's upper partials fold back
 *     into the music as noise. PlayCity taught us that one (psg.c);
 *   - mono, since the card has one audio path: left and right averaged;
 *   - tremolo and vibrato timed for that rate, from the chip's own counts;
 *   - attacks a little faster, as the chip's rounding makes them (op_env);
 *   - its tables are placed by LS4_HOT_DATA (see opl_dev.c, OPL_HOLE);
 *   - opl3_active(), so a silent chip costs the mixer nothing.
 */
#include "opl3.h"
#include "ls4_hot.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>

#define FAST(name) LS4_HOT(name)
#define N OPL3_BLOCK
#define OUT_HZ (2.0f * OPL3_OUT_HZ)             // made at twice the output's rate
#define FM_HZ  (14318180.0f / 288.0f)           // 49716: an AdLib's, a Sound Blaster's and a YMF262's
#define ATT_MAX (0x3FFu << 16)
#define QUIET   (0x380u << 16)

enum { ATTACK, DECAY, SUSTAIN, RELEASE };

static LS4_HOT_DATA int16_t sine[1024];                      // +-32767
static LS4_HOT_DATA uint16_t exp64[64];                      // 2^(-i/64), Q15
static LS4_HOT_DATA uint32_t dec_fm[64], att_fm[64];         // the envelope's move a block at each rate: down (Q16), attack's share (Q16)

typedef struct {
    uint32_t phase, step, step_vib;             // of 2^32 a turn, a sample; what an eighth of the deepest vibrato adds
    uint32_t env;                               // attenuation, Q16 (64 is 6 dB)
    int32_t gain;                               // at the last block's end (Q15 << 8)
    uint32_t sus;
    uint16_t tl;                                // total level + key scaling
    uint8_t state, wave, am, key;
    uint8_t rate[4];
} op_t;
typedef struct { int32_t fb0, fb1; uint8_t alg, fb, pan, four; } fch_t;
static LS4_HOT_DATA op_t op[36];
static LS4_HOT_DATA fch_t fch[18];
static LS4_HOT_DATA uint8_t fr[512];
static uint32_t lfo_am, lfo_pm;                 // samples
static uint32_t noise = 1;

static inline __attribute__((always_inline)) uint32_t gain_of(uint32_t a) { return a >= 0x3FF ? 0 : (uint32_t)exp64[a & 63] >> (a >> 6); }   // Q15

// a waveform's value at x (0-1023, a turn), +-32767: op_run's and the feedback's loops, one for each
#define WAVES(LOOP) switch (wave) { \
    case 0: LOOP(sine[x]) break; \
    case 1: LOOP(x & 512 ? 0 : sine[x]) break; \
    case 2: LOOP(sine[x & 511]) break; \
    case 3: LOOP(x & 256 ? 0 : sine[x & 511]) break; \
    case 4: LOOP(x & 512 ? 0 : sine[x * 2]) break; \
    case 5: LOOP(x & 512 ? 0 : sine[x * 2 & 511]) break; \
    case 6: LOOP(x & 512 ? -32767 : 32767) break; \
    default: LOOP(x & 512 ? -(int32_t)(exp64[(1023 - x) * 2 & 63] >> ((1023 - x) >> 5)) : (int32_t)(exp64[x * 2 & 63] >> (x >> 5))) break; }

// an operator for a block (+-8191): its phase moved by mod (another's output) when there is one, its gain
// going up by dg a sample; added to out, or put there
static inline __attribute__((always_inline)) uint32_t op_run(uint32_t ph, const uint32_t st, int32_t g, const int32_t dg, const unsigned wave,
                                                             const int32_t *mod, int32_t *out, const int add) {
#define PLAIN(E) for (int i = 0; i < N; i++) { const uint32_t x = (mod ? ph + ((uint32_t)mod[i] << 21) : ph) >> 22; ph += st; g += dg; \
        const int32_t o = ((E) * (g >> 8)) >> 17; if (add) out[i] += o; else out[i] = o; }
    WAVES(PLAIN)
    return ph;
}
static uint32_t FAST(run_plain)(uint32_t ph, uint32_t st, int32_t g, int32_t dg, unsigned wave, int32_t *out) { return op_run(ph, st, g, dg, wave, 0, out, 0); }
static uint32_t FAST(run_plain_add)(uint32_t ph, uint32_t st, int32_t g, int32_t dg, unsigned wave, int32_t *out) { return op_run(ph, st, g, dg, wave, 0, out, 1); }
static uint32_t FAST(run_mod)(uint32_t ph, uint32_t st, int32_t g, int32_t dg, unsigned wave, const int32_t *mod, int32_t *out) { return op_run(ph, st, g, dg, wave, mod, out, 0); }
static uint32_t FAST(run_mod_add)(uint32_t ph, uint32_t st, int32_t g, int32_t dg, unsigned wave, const int32_t *mod, int32_t *out) { return op_run(ph, st, g, dg, wave, mod, out, 1); }
static uint32_t FAST(run_fb)(uint32_t ph, uint32_t st, int32_t g, int32_t dg, unsigned wave, fch_t *c, int32_t *out) {
    int32_t a = c->fb0, b = c->fb1;             // (its own last two outputs move its phase)
    const unsigned sh = 10u - c->fb;
#define FEED(E) for (int i = 0; i < N; i++) { const uint32_t x = (ph + ((uint32_t)((a + b) >> sh) << 22)) >> 22; ph += st; g += dg; a = b; \
        b = ((E) * (g >> 8)) >> 17; out[i] = b; }
    WAVES(FEED)
    c->fb0 = a; c->fb1 = b;
    return ph;
}

// the envelope a block on -> the gain it ends at (Q15 << 8; 0: not heard)
static int32_t FAST(op_env)(op_t *o, uint32_t am) {
    if (o->state == ATTACK) {
        // The chip steps by a sixteenth of env + 1, rounded UP, which on average is (env + 8.5) / 16: without the
        // half step a slow attack came out 15% too long (against ymfm, 2026-12-23).
        const uint32_t k = att_fm[o->rate[ATTACK]], d = (uint32_t)(((uint64_t)(o->env + 557056u) * k) >> 16);
        if (d >= o->env) { o->env = 0; o->state = DECAY; } else o->env -= d;
    } else {
        if (o->state == DECAY && o->env >= o->sus) o->state = SUSTAIN;   // (first: with a sustain level of 0 there is no decay)
        o->env += dec_fm[o->rate[o->state]];
        if (o->env > ATT_MAX) o->env = ATT_MAX;
        if (o->state == DECAY && o->env >= o->sus) { o->env = o->sus; o->state = SUSTAIN; }   // (a block's step can be 6 dB)
    }
    if (o->env >= QUIET) return 0;
    return (int32_t)(gain_of((o->env >> 16) + o->tl + (o->am ? am : 0u)) << 8);
}
// operator o into out (fb: its channel, when it feeds itself) -> false: silent (out all 0, or left as it was when adding)
static bool FAST(op_play)(op_t *o, uint32_t am, int32_t pm, const int32_t *mod, fch_t *fb, int32_t *out, bool add) {
    const int32_t g1 = op_env(o, am), g0 = o->gain;
    const uint32_t st = o->step + (uint32_t)((int32_t)o->step_vib * pm);
    if (!(g0 | g1)) {
        o->phase += st * N;
        if (fb) fb->fb0 = fb->fb1 = 0;
        if (!add) for (int i = 0; i < N; i++) out[i] = 0;
        return false;
    }
    o->gain = g1;
    const int32_t dg = (g1 - g0) / N;
    if (fb && fb->fb) o->phase = run_fb(o->phase, st, g0, dg, o->wave, fb, out);
    else if (mod) o->phase = add ? run_mod_add(o->phase, st, g0, dg, o->wave, mod, out) : run_mod(o->phase, st, g0, dg, o->wave, mod, out);
    else o->phase = add ? run_plain_add(o->phase, st, g0, dg, o->wave, out) : run_plain(o->phase, st, g0, dg, o->wave, out);
    return true;
}

// one operator's output at phase x (0-1023), gain g
static inline __attribute__((always_inline)) int32_t wave_at(unsigned wave, uint32_t x, int32_t g) {
    int32_t v = 0;
#define ONE(E) v = (E);
    WAVES(ONE)
    return (v * (g >> 8)) >> 17;
}
// drum mode's channels 7 and 8: hi-hat, snare, tom, cymbal (operators 13 16 14 17), whose phases come from
// each other's and from noise
static void FAST(drums)(uint32_t am, int32_t pm, int32_t *l7, int32_t *l8) {
    op_t *hh = &op[14], *sd = &op[15], *cy = &op[17];
    op_play(&op[16], am, pm, 0, 0, l8, false);
    const int32_t h1 = op_env(hh, am), s1 = op_env(sd, am), c1 = op_env(cy, am);
    int32_t gh = hh->gain, gs = sd->gain, gc = cy->gain;
    const int32_t dh = (h1 - gh) / N, ds = (s1 - gs) / N, dc = (c1 - gc) / N;
    hh->gain = h1; sd->gain = s1; cy->gain = c1;
    const uint32_t sh = hh->step + (uint32_t)((int32_t)hh->step_vib * pm), sc = cy->step + (uint32_t)((int32_t)cy->step_vib * pm);
    for (int i = 0; i < N; i++) {
        const uint32_t p = hh->phase >> 22, q = cy->phase >> 22, nb = noise & 1;
        hh->phase += sh; cy->phase += sc;
        noise = (noise >> 1) ^ (nb ? 0x800302u : 0u);
        const uint32_t sel = (((p >> 2) ^ (p >> 7)) | (p >> 3) | ((q >> 5) ^ (q >> 3))) & 1;
        gh += dh; gs += ds; gc += dc;
        l7[i] = wave_at(hh->wave, sel << 9 | (0xD0u >> (2 * (nb ^ sel))), gh) + wave_at(sd->wave, (0x100u << (p >> 8 & 1)) ^ nb << 8, gs);
        l8[i] += wave_at(cy->wave, 0x100u | sel << 9, gc);
    }
}

// tremolo and vibrato: 13440 and 8192 of the chip's samples a turn
#define AM_LEN ((uint32_t)(13440.0f * OUT_HZ / FM_HZ))
#define PM_LEN ((uint32_t)(8192.0f * OUT_HZ / FM_HZ))

// the next N samples at twice the output rate, both sides added: +-8191 a channel on each side it is on
static void FAST(fm_block)(int32_t out[N]) {
    int32_t suml[N], sumr[N], a[N], b[N], o[N];
    for (int i = 0; i < N; i++) suml[i] = sumr[i] = 0;
    // tremolo: a triangle of 3.7 Hz, 1 or 4.8 dB deep; vibrato: 8 steps at 6.1 Hz, 7 or 14 cents
    lfo_am += N; if (lfo_am >= AM_LEN) lfo_am -= AM_LEN;
    lfo_pm += N; if (lfo_pm >= PM_LEN) lfo_pm -= PM_LEN;
    uint32_t am = lfo_am * 105u / (AM_LEN / 2u); if (am > 105u) am = 210u - am;
    am = fr[0xBD] & 0x80 ? am >> 1 : am >> 3;
    static LS4_HOT_DATA int8_t pm_steps[8] = { 0, 4, 8, 4, 0, -4, -8, -4 };
    int32_t pm = pm_steps[lfo_pm * 8u / PM_LEN]; if (!(fr[0xBD] & 0x40)) pm >>= 1;
    const bool drum = fr[0xBD] & 0x20;
    for (int n = 0; n < 18; n++) {
        fch_t *c = &fch[n];
        if (drum && n >= 6 && n <= 8) {         // (drum mode's outputs are twice as loud)
            if (n == 6) {
                op_play(&op[12], am, pm, 0, c, a, false);
                op_play(&op[13], am, pm, c->alg ? 0 : a, 0, o, false);
            } else if (n == 7) { drums(am, pm, o, b); }
            else for (int i = 0; i < N; i++) o[i] = b[i];
            if (c->pan & 1) for (int i = 0; i < N; i++) suml[i] += 2 * o[i];
            if (c->pan & 2) for (int i = 0; i < N; i++) sumr[i] += 2 * o[i];
            continue;
        }
        if (c->four == 2) continue;             // (the other half of a four-operator one)
        op_t *o1 = &op[2 * n], *o2 = o1 + 1;
        bool heard = true;
        const bool m1 = op_play(o1, am, pm, 0, c, a, false);
        if (!c->four) {
            if (c->alg) { heard = op_play(o2, am, pm, 0, 0, a, true) || m1; for (int i = 0; heard && i < N; i++) o[i] = a[i]; }
            else heard = op_play(o2, am, pm, m1 ? a : 0, 0, o, false);
        } else {
            op_t *o3 = &op[2 * (n + 3)], *o4 = o3 + 1;
            switch (c->alg | fch[n + 3].alg << 1) {
            case 0: op_play(o2, am, pm, a, 0, b, false); op_play(o3, am, pm, b, 0, a, false); op_play(o4, am, pm, a, 0, o, false); break;
            case 1: op_play(o2, am, pm, 0, 0, b, false); op_play(o3, am, pm, b, 0, o, false); op_play(o4, am, pm, o, 0, a, true); for (int i = 0; i < N; i++) o[i] = a[i]; break;
            case 2: op_play(o2, am, pm, a, 0, o, false); op_play(o3, am, pm, 0, 0, b, false); op_play(o4, am, pm, b, 0, o, true); break;
            default: op_play(o2, am, pm, 0, 0, b, false); op_play(o3, am, pm, b, 0, a, true); op_play(o4, am, pm, 0, 0, a, true); for (int i = 0; i < N; i++) o[i] = a[i]; break;
            }
        }
        if (!heard) o[0] = o[1] = o[2] = o[3] = o[4] = o[5] = o[6] = o[7] = 0;
        if (!heard) continue;
        if (c->pan & 1) for (int i = 0; i < N; i++) suml[i] += o[i];
        if (c->pan & 2) for (int i = 0; i < N; i++) sumr[i] += o[i];
    }
    // the chip clips each side at 16 bits; a channel is +-4084 there and +-8191 here
    for (int i = 0; i < N; i++) {
        const int32_t l = suml[i] > 65535 ? 65535 : suml[i] < -65536 ? -65536 : suml[i];
        const int32_t r = sumr[i] > 65535 ? 65535 : sumr[i] < -65536 ? -65536 : sumr[i];
        out[i] = (l + r) >> 1;
    }
}

static void fm_channel(int n);
static int op_at(unsigned reg) {                // register offset 0-21 (+&100) -> our operator (two a channel, together), or -1
    const unsigned r = reg & 0x1F;
    if (r > 21 || (r & 7) > 5) return -1;
    const unsigned ch = (r >> 3) * 3 + (r & 7) % 3 + (reg & 0x100 ? 9 : 0);
    return (int)(2 * ch + ((r & 7) > 2));
}
static void fm_op(int i) {                      // an operator's settings worked out from the registers
    op_t *o = &op[i];
    const int ch = i / 2, c9 = ch % 9, bank = ch > 8 ? 0x100 : 0;
    const int r = bank + (c9 / 3) * 8 + c9 % 3 + (i & 1) * 3;
    const int hc = ch >= 3 && fch[ch].four == 2 ? ch - 3 : ch, hr = (hc > 8 ? 0x100 : 0) + hc % 9;   // (four operators: the first half's pitch and key)
    const uint32_t f = fr[0xA0 + hr] | (fr[0xB0 + hr] & 3u) << 8, blk = fr[0xB0 + hr] >> 2 & 7u;
    static const uint8_t mul2[16] = { 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30 };
    const uint8_t v20 = fr[0x20 + r], v40 = fr[0x40 + r], v60 = fr[0x60 + r], v80 = fr[0x80 + r];
    o->step = (uint32_t)(uint64_t)((float)((f << blk) * mul2[v20 & 15]) * (2048.0f * FM_HZ / OUT_HZ));
    o->step_vib = v20 & 0x40 ? (uint32_t)((float)(((f >> 7) << blk) * mul2[v20 & 15]) * (256.0f * FM_HZ / OUT_HZ)) : 0;
    o->am = v20 >> 7;
    static const uint8_t ksl[16] = { 0, 24, 32, 37, 40, 43, 45, 47, 48, 50, 51, 52, 53, 54, 55, 56 };
    static const uint8_t ksl_shift[4] = { 0, 2, 1, 3 };
    int k = v40 >> 6 ? ksl[f >> 6] - 8 * (7 - (int)blk) : 0;
    o->tl = (uint16_t)((v40 & 63) * 8 + (k > 0 ? k << ksl_shift[v40 >> 6] : 0));
    uint32_t sl = v80 >> 4; sl |= (sl + 1) & 16; o->sus = sl << 21;
    const uint32_t kc = blk << 1 | (f >> (fr[0x08] & 0x40 ? 8 : 9) & 1u), ks = v20 & 0x10 ? kc : kc >> 2;
    const uint8_t raw[4] = { v60 >> 4, v60 & 15, v20 & 0x20 ? 0 : v80 & 15, v80 & 15 };
    for (int e = 0; e < 4; e++) { uint32_t q = raw[e] ? raw[e] * 4u + ks : 0; o->rate[e] = (uint8_t)(q > 63 ? 63 : q); }
    o->wave = fr[0xE0 + r] & (fr[0x105] & 1 ? 7 : 3);
    static const uint8_t drum_bit[6] = { 0x10, 0x10, 0x01, 0x08, 0x04, 0x02 };
    const uint8_t key = (fr[0xB0 + hr] >> 5 & 1) | (i >= 12 && i < 18 && fr[0xBD] & 0x20 && fr[0xBD] & drum_bit[i - 12] ? 1 : 0);
    if (key && !o->key) { o->state = ATTACK; o->phase = 0; if (o->rate[ATTACK] >= 62) o->env = 0; }
    else if (!key && o->key) o->state = RELEASE;
    o->key = key;
}
static void fm_channel(int n) {
    fch_t *c = &fch[n];
    const int r = (n > 8 ? 0x100 : 0) + n % 9, v = fr[0xC0 + r], c9 = n % 9;
    c->alg = v & 1; c->fb = v >> 1 & 7;
    c->pan = fr[0x105] & 1 ? v >> 4 & 3 : 3;
    c->four = c9 < 6 && fr[0x105] & 1 && fr[0x104] >> (c9 % 3 + (n > 8 ? 3 : 0)) & 1 ? (c9 < 3 ? 1 : 2) : 0;
    if (c->four == 2) c->pan = 0;
    fm_op(2 * n); fm_op(2 * n + 1);
    if (c->four == 1) { fch[n + 3].four = 2; fm_op(2 * n + 6); fm_op(2 * n + 7); }
}
void opl3_write(unsigned reg, uint8_t v) {
    reg &= 0x1FF;
    fr[reg] = v;
    const unsigned r = reg & 0xFF;
    if (reg == 0xBD) for (int i = 12; i < 18; i++) fm_op(i);   // (the drums' keys)
    else if (r == 0x08 || reg == 0x104 || reg == 0x105) for (int n = 0; n < 18; n++) fm_channel(n);
    else if ((r >= 0x20 && r < 0xA0) || r >= 0xE0) { const int i = op_at(reg & 0x11F); if (i >= 0) fm_op(i); }
    else if (r >= 0xA0 && r < 0xD0 && (r & 15) < 9) fm_channel((int)(r & 15) + (reg & 0x100 ? 9 : 0));
}

// ---------------------------------------------------------------- down to the output's rate
// A half-band low-pass: 23 taps, every other one zero but the middle. Flat to 8 kHz (-0.1 dB), -3 dB at 9.8 kHz,
// and 50 dB down on what would fold into the band below 8 kHz. host/opl3_test.c measures it.
#define HB_TAPS 23
static LS4_HOT_DATA int32_t hb[6] = { 20612, -6127, 2897, -1410, 615, -203 };   // the odd taps out from the middle, Q16 (the middle: 32768)
static LS4_HOT_DATA int32_t hist[HB_TAPS - 1 + N];

void FAST(opl3_block)(int32_t out[OPL3_OUT]) {
    fm_block(&hist[HB_TAPS - 1]);
    for (int k = 0; k < OPL3_OUT; k++) {
        const int32_t *m = &hist[2 * k + 1 + HB_TAPS / 2];
        int64_t s = (int64_t)m[0] * 32768;
        for (int i = 0; i < 6; i++) s += (int64_t)hb[i] * (m[2 * i + 1] + m[-2 * i - 1]);
        out[k] = (int32_t)(s >> 16);
    }
    for (int i = 0; i < HB_TAPS - 1; i++) hist[i] = hist[i + N];
}

bool opl3_active(void) {
    for (int i = 0; i < 36; i++) if (op[i].key || op[i].gain || op[i].env < QUIET) return true;
    return false;
}

void opl3_reset(void) {
    memset(op, 0, sizeof op); memset(fch, 0, sizeof fch); memset(fr, 0, sizeof fr); memset(hist, 0, sizeof hist);
    for (int i = 0; i < 36; i++) { op[i].env = ATT_MAX; op[i].state = RELEASE; }
    lfo_am = lfo_pm = 0; noise = 1;
    for (int i = 0; i < 18; i++) fm_channel(i);
}

void opl3_init(void) {
    for (int i = 0; i < 1024; i++) sine[i] = (int16_t)(32767.0f * sinf(((float)i + 0.5f) * 6.2831853f / 1024.0f));
    for (int i = 0; i < 64; i++) exp64[i] = (uint16_t)(32767.0f * exp2f((float)-i / 64.0f));
    for (int r = 0; r < 64; r++) {              // the chip's steps a sample at rate r: (4 + r's low bits) / 8 x 2^(r / 4 - 11), on average
        const int low = r < 4 ? 0 : r < 8 ? r & 2 : r & 3;   // (the slowest eight have only two patterns)
        const float inc = r < 2 ? 0 : r >= 60 ? 8.0f : ldexpf((float)(4 + low) / 8.0f, (r >> 2) - 11);
        const float nf = N * FM_HZ / OUT_HZ;
        dec_fm[r] = (uint32_t)(inc * nf * 65536.0f);
        const float left = inc < 16 ? 1.0f - inc / 16.0f : 0;
        att_fm[r] = (uint32_t)(65536.0f * (1.0f - powf(left, nf)));
    }
    opl3_reset();
}
