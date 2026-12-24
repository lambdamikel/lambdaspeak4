/*  opl3.c and opl_dev.c on the host.  LambdaSpeak 4, GPL-3.
 *
 *  The reference is ymfm (Aaron Giles), which is not in this repository: the
 *  numbers marked "ymfm" were measured with it on 2026-12-23, from the same
 *  register writes, over fifty-odd cases -- every waveform, feedback, multiple
 *  and key scaling, four-operator voices, the drums, slow and fast envelopes,
 *  and the whole of opl_demo.c. docs/adlib.md has the table. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/opl3.c"        /* its insides too: the filter's taps */
#include "opl_dev.h"
#include "opl_demo.h"

static int failed, checks;
static void check(const char *what, bool ok, const char *fmt, double a, double b)
{
    char d[80];
    snprintf(d, sizeof d, fmt, a, b);
    printf("%s  %s: %s\n", ok ? "ok  " : "FAIL", what, d);
    checks++;
    if (!ok) failed++;
}
static void voice(unsigned ch, const uint8_t m[5], const uint8_t c[5], uint8_t fb)
{
    static const uint8_t o1[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 }, base[5] = { 0x20, 0x40, 0x60, 0x80, 0xE0 };
    const unsigned b = ch > 8 ? 0x100u : 0u;
    for (int i = 0; i < 5; i++) { opl3_write(b + base[i] + o1[ch % 9], m[i]); opl3_write(b + base[i] + o1[ch % 9] + 3, c[i]); }
    opl3_write(b + 0xC0 + ch % 9, fb | 0x30);
}
static void key(unsigned ch, unsigned f, unsigned blk, bool on)
{
    const unsigned b = ch > 8 ? 0x100u : 0u;
    opl3_write(b + 0xA0 + ch % 9, (uint8_t)f);
    opl3_write(b + 0xB0 + ch % 9, (uint8_t)((on ? 0x20 : 0) | blk << 2 | f >> 8));
}
static int32_t buf[22050 * 3];
static int nb;
static void run(double secs) { for (int n = (int)(secs * OPL3_OUT_HZ); n > 0; n -= OPL3_OUT, nb += OPL3_OUT) opl3_block(&buf[nb]); }
static double rms(double from, double len)
{
    double s = 0; const int a = (int)(from * OPL3_OUT_HZ), n = (int)(len * OPL3_OUT_HZ);
    for (int i = a; i < a + n; i++) s += (double)buf[i] * buf[i];
    return sqrt(s / n);
}
static double db(double x) { return 20 * log10(x / 32768 + 1e-9); }
static double tone_at(double hz, double from, double len)       /* Goertzel, windowed */
{
    double re = 0, im = 0; const int a = (int)(from * OPL3_OUT_HZ), n = (int)(len * OPL3_OUT_HZ);
    for (int i = 0; i < n; i++) {
        const double w = 0.5 - 0.5 * cos(2 * M_PI * i / n), p = 2 * M_PI * hz * i / OPL3_OUT_HZ;
        re += w * buf[a + i] * cos(p); im += w * buf[a + i] * sin(p);
    }
    return 4 * sqrt(re * re + im * im) / n;
}
static void fresh(bool opl3) { opl3_init(); opl3_write(0x105, opl3); opl3_write(1, 0x20); nb = 0; }

int main(void)
{
    static const uint8_t off[5] = { 1, 63, 0xF0, 0x0F, 0 }, sine_v[5] = { 0x21, 0, 0xF0, 0x0F, 0 };
    /* the filter on the way down */
    double worst_pass = 0, worst_stop = -200;
    for (double f = 0; f <= 22000; f += 100) {
        double h = 0.5;
        for (int i = 0; i < 6; i++) h += 2.0 * hb[i] / 65536.0 * cos(2 * M_PI * f / (2 * OPL3_OUT_HZ) * (2 * i + 1));
        const double d = 20 * log10(fabs(h) + 1e-9);
        if (f <= 8000 && fabs(d) > fabs(worst_pass)) worst_pass = d;
        if (f >= 2 * OPL3_OUT_HZ / 2 - 8000 && d > worst_stop) worst_stop = d;
    }
    check("filter: to 8 kHz, and what would fold in below 8 kHz", fabs(worst_pass) < 0.3 && worst_stop < -30, "%.2f dB, %.1f dB", worst_pass, worst_stop);

    /* pitch and level: F-number 580 in block 4 is 439.98 Hz */
    fresh(true); voice(0, off, sine_v, 0); key(0, 580, 4, true); run(1.0);
    check("a sine at 440 Hz: level at 440, against 441", tone_at(440, .1, .8) > 8000 && tone_at(442.5, .1, .8) < 100, "%.0f, %.0f", tone_at(440, .1, .8), tone_at(442.5, .1, .8));

    /* a slow envelope: attack, decay and release 5 (ymfm: -38.7 -22.5 -16.2 -27.0 dB) */
    static const uint8_t e5[5] = { 0x21, 0, 0x55, 0x45, 0 };
    fresh(true); voice(0, off, e5, 0); run(.02); key(0, 0x244, 4, true); run(1.18); key(0, 0x244, 4, false); run(1.0);
    static const double at[6] = { .05, .08, .12, .6, 1.4, 1.7 }, want[6] = { -38.7, -22.5, -16.2, -27.0, -38.3, -54.8 };
    double w = 0; for (int i = 0; i < 6; i++) { const double d = db(rms(at[i], .012)) - want[i]; if (fabs(d) > fabs(w)) w = d; }
    check("envelope 5 at six moments, against ymfm", fabs(w) < 1.2, "worst %.2f dB of %.0f", w, 6);

    /* silence costs nothing: it knows when it is over */
    fresh(true); const bool before = opl3_active();
    voice(0, off, sine_v, 0); key(0, 580, 4, true); run(.1); const bool during = opl3_active();
    key(0, 580, 4, false); run(.2);
    check("active before, during; after the release", !before && during && !opl3_active(), "%.0f %.0f", before, during);

    /* an AdLib program knows nothing of OPL3's bits: four waveforms, no panning */
    fresh(false); static const uint8_t sq[5] = { 0x21, 0, 0xF0, 0x0F, 6 }; voice(0, off, sq, 0); opl3_write(0xC0, 0); key(0, 580, 4, true); run(.3);
    const double second = tone_at(880, .1, .2);         /* wave 6 is a square: no 2nd harmonic. 6 & 3 is 2: rectified, nearly all of it */
    check("OPL2: wave 6 is wave 2, and no pan bits still sounds", second > 1500 && tone_at(440, .1, .2) < 50, "880 Hz %.0f, 440 Hz %.0f", second, tone_at(440, .1, .2));

    /* a bright voice, high up: what is in it that is not a harmonic. Modulator at three times the pitch, -15 dB.
       Made straight at 22 kHz this is where the partials fold back; docs/adlib.md has the figures. */
    static const uint8_t bm[5] = { 0x23, 0x14, 0xF0, 0x0F, 0 };
    fresh(true); voice(0, bm, sine_v, 0); key(0, 580, 5, true); run(1.0);
    /* every 2.5 Hz from 50 to 8000, 0.4 s of it under a Blackman window */
    double harm = 0, rest = 0; const int len = 8818; const double f0 = 580.0 * 32 / 1048576 * 49715.9;
    for (double f = 50; f < 8000; f += 2.5) {
        double re = 0, im = 0, c = 1, d = 0; const double cw = cos(2 * M_PI * f / OPL3_OUT_HZ), sw = sin(2 * M_PI * f / OPL3_OUT_HZ);
        for (int i = 0; i < len; i++) {
            const double x = 2 * M_PI * i / len, v = buf[4000 + i] * (0.42 - 0.5 * cos(x) + 0.08 * cos(2 * x)), c1 = c * cw - d * sw;
            re += v * c; im += v * d; d = c * sw + d * cw; c = c1;
        }
        const double off_by = fabs(f / f0 - floor(f / f0 + 0.5)) * f0;
        *(off_by < 12 ? &harm : &rest) += re * re + im * im;
    }
    check("a bright voice at 880 Hz: between its harmonics (ymfm: -46)", 10 * log10(rest / (harm + rest)) < -40, "%.1f dB below 8 kHz%.0s", 10 * log10(rest / (harm + rest)), 0);

    /* the drums sound, and stop */
    fresh(false);
    static const uint8_t hh[5] = { 1, 0, 0xF7, 0xB5, 0 }; voice(7, hh, hh, 0); voice(6, hh, hh, 0); voice(8, hh, hh, 0);
    key(6, 0x200, 2, false); key(7, 0x150, 2, false); key(8, 0x1C0, 1, false);
    double least = 1e9; for (int k = 0; k < 5; k++) { nb = 0; opl3_write(0xBD, 0x20); opl3_write(0xBD, (uint8_t)(0x20 | 1 << k)); run(.1); const double r = rms(0, .05); if (r < least) least = r; }
    check("five drums, the quietest", least > 300, "rms %.0f of %.0f", least, 8191);

    /* ---- the ports, the queue, the ring ---- */
    opl_stats_t s; uint32_t t = 0xFFFF0000u;            /* the clock goes round during it */
    opl_dev_init(); opl_demo_start(t);
    bool on = true; double take = 0; int n = 0, loud = 0; long peak = 0;
    while (on || n < 22046) {
        on = opl_demo_tick(t);
        opl_service(t);
        t += 100; take += 2.2045855;
        if (take >= 256) { take -= 256; for (int i = 0; i < 256; i++) { const int v = opl_mix(); if (abs(v) > peak) peak = abs(v); if (abs(v) > 300) loud++; if (!on) n++; } }
    }
    opl_dev_stats(&s);
    check("the Canon: writes lost, samples missing", s.lost == 0 && s.dry == 0 && s.skipped == 0, "%.0f, %.0f", s.lost, s.dry);
    check("the Canon: loud enough, never clipped", peak > 12000 && peak < 32767, "peak %.0f, %.0f samples heard", peak, loud);
    check("and it stops by itself", !s.running, "running %.0f, %.0f writes", s.running, s.writes);

    /* core 1 away for 25 ms, as when DECtalk starts a sentence: made up, in time */
    opl_demo_load(t); uint32_t away = 0;
    for (int k = 0; k < 20000; k++) { if (k == 9000) away = 250; if (away) away--; else opl_service(t); t += 100; take += 2.2045855; if (take >= 256) { take -= 256; for (int i = 0; i < 256; i++) opl_mix(); } }
    opl_dev_stats(&s);
    check("core 1 away for 17 ms at the worst moment, 25 at this one", s.skipped == 0 && s.dry < 200, "%.0f left out, %.0f missing", s.skipped, s.dry);

    /* off means off, and register &1FF is not a way to reset it */
    opl_bus_write(0xFFC6, 0xFF, t); opl_bus_write(0xFFC7, 0, t); for (int k = 0; k < 100; k++) { t += 100; opl_service(t); }
    const bool still = opl3_active();
    opl_bus_reset(t); for (int k = 0; k < 4000; k++) { t += 100; opl_service(t); take += 2.2045855; if (take >= 256) { take -= 256; for (int i = 0; i < 256; i++) opl_mix(); } }
    opl_dev_stats(&s);
    check("&1FF does nothing, a peripheral reset silences it", still && !s.running, "%.0f, %.0f", still, s.running);
    opl_dev_enable(false); opl_bus_write(0xFFC4, 0xB0, t); opl_bus_write(0xFFC5, 0x31, t); opl_service(t + 1000); opl_dev_stats(&s);
    check("switched off, it takes nothing", s.writes == 0 && !s.running, "%.0f writes, running %.0f", s.writes, s.running);

    printf("%d of %d checks passed\n", checks - failed, checks);
    return failed != 0;
}
