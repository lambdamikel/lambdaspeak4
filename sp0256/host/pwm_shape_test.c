/* pwm_shape.h: the code the card runs, checked on the PC. LambdaSpeak 4, GPL-3. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "pwm_shape.h"

static int fails;
static void check(int ok, const char *what)
{
    printf("  %-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/*  Noise under 10.5 kHz against a tone, in dB: a DFT of the duties, one window
 *  of whole tone cycles with a Hann window over it. */
#define NS 2205
static double snr(double hz, double db, int shaped)
{
    static double x[NS * PWM_SUBS];
    pwm_shape_t s = { 0, 0 };
    const double rate = 22050.0, amp = 32767.0 * pow(10.0, db / 20.0);
    const int n = NS * PWM_SUBS, tone = (int)lround(hz * NS / rate);
    for (int i = 0; i < NS; i++) {
        const int32_t v = (int32_t)lround(amp * sin(2 * M_PI * tone * i / NS));
        uint16_t o[PWM_SUBS];
        if (shaped) pwm_shape(&s, v, o);
        for (int j = 0; j < PWM_SUBS; j++)
            x[i * PWM_SUBS + j] = (shaped ? o[j] / (double)PWM_LEVELS : ((v >> 8) + 128) / 256.0) - 0.5;
    }
    double sig = 0, noise = 0;
    for (int k = 3; k < 1050; k++) {
        double re = 0, im = 0;
        const double c = cos(2 * M_PI * k / n), d = sin(2 * M_PI * k / n);
        double cr = 1, ci = 0;
        for (int i = 0; i < n; i++) {
            const double w = x[i] * (0.5 - 0.5 * cos(2 * M_PI * i / n));
            re += w * cr; im += w * ci;
            const double t = cr * c - ci * d; ci = cr * d + ci * c; cr = t;
        }
        if (abs(k - tone) < 4) sig += re * re + im * im; else noise += re * re + im * im;
    }
    return 10 * log10(sig / noise);
}

int main(void)
{
    pwm_shape_t s = { 0, 0 };
    uint16_t o[PWM_SUBS];
    int lo = 9999, hi = -1, still = 1;
    puts("pwm_shape:");

    /* Everything that could push it over a rail: noise, full-scale square, DC. */
    srand(1);
    for (int i = 0; i < 2000000; i++) {
        const int32_t v = i < 1000000 ? (rand() & 0xFFFF) - 32768
                        : i < 1500000 ? ((i / 7) & 1 ? 32767 : -32768)
                        : i < 1750000 ? 32767 : -32768;
        pwm_shape(&s, v, o);
        for (int j = 0; j < PWM_SUBS; j++) { if (o[j] < lo) lo = o[j]; if (o[j] > hi) hi = o[j]; }
    }
    printf("  duties seen: %d to %d of 0 to %d\n", lo, hi, PWM_LEVELS);
    check(lo >= 0 && hi <= PWM_LEVELS, "never past a rail, whatever goes in");

    for (int i = 0; i < 1000; i++) {
        pwm_shape(&s, 0, o);
        for (int j = 0; j < PWM_SUBS; j++) still &= o[j] == PWM_MID;
    }
    check(still, "silence after a sound is one constant duty, from the first sample");

    double worst = 0;
    for (int32_t v = -32768; v < 32768; v += 1111) {
        double sum = 0;
        s.e1 = s.e2 = 0;
        for (int i = 0; i < 4000; i++) { pwm_shape(&s, v, o); for (int j = 0; j < PWM_SUBS; j++) sum += o[j]; }
        const double want = PWM_MID + v * (2.0 * PWM_SWING) / 65536.0, got = sum / (4000.0 * PWM_SUBS);
        if (fabs(got - want) > worst) worst = fabs(got - want);
    }
    printf("  worst mean error of a constant: %.5f of a step\n", worst);
    check(worst < 0.001, "a constant comes out at its exact level on average");

    const double a = snr(440, -20, 1), a0 = snr(440, -20, 0), b = snr(440, -40, 1), b0 = snr(440, -40, 0);
    printf("  440 Hz at -20 dB: %.1f dB (8 bits: %.1f);  at -40 dB: %.1f (8 bits: %.1f)\n", a, a0, b, b0);
    check(a > a0 + 20 && b > b0 + 20, "at least 20 dB quieter than 8 bits");

    puts(fails ? "FAILED" : "all ok");
    return fails != 0;
}
