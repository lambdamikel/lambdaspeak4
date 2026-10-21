/* Host-side renderer: turns allophone sequences into a WAV, so the emulation
   can be checked (and compared against a real SP0256-AL2) without hardware.
   LambdaSpeak 4, GPL-3.

   usage: render_wav out.wav --sweep
          render_wav out.wav --demo
          render_wav out.wav HH1 EH LL OW
          render_wav out.wav 27 7 45 53
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include "sp0256_resample.h"

static uint32_t out_rate = SP0256_SAMPLE_RATE;
static sp0256_rs_t rs;

static void put32(FILE *f, uint32_t v){ fputc(v&255,f); fputc((v>>8)&255,f); fputc((v>>16)&255,f); fputc((v>>24)&255,f); }
static void put16(FILE *f, uint16_t v){ fputc(v&255,f); fputc((v>>8)&255,f); }

static void wav_header(FILE *f, uint32_t nsamples)
{
    uint32_t data = nsamples * 2;
    fwrite("RIFF",1,4,f); put32(f, 36 + data); fwrite("WAVE",1,4,f);
    fwrite("fmt ",1,4,f); put32(f,16); put16(f,1); put16(f,1);
    put32(f, out_rate); put32(f, out_rate*2); put16(f,2); put16(f,16);
    fwrite("data",1,4,f); put32(f, data);
}

/* ~200 ms of silence so players do not clip the tail */
#define MAX_SAMPLES (SP0256_SAMPLE_RATE * 120)

static int push_word(const char *tok)
{
    int a;
    if (tok[0] >= '0' && tok[0] <= '9') a = atoi(tok);
    else a = sp0256_al2_lookup(tok);
    if (a < 0 || a >= SP0256_ALLOPHONE_COUNT) {
        fprintf(stderr, "unknown allophone: %s\n", tok);
        return 0;
    }
    if (!sp0256_speak_push((uint8_t)a)) { fprintf(stderr, "queue full\n"); return 0; }
    return 1;
}

static void push_list(const char *list)
{
    char buf[512]; strncpy(buf, list, sizeof buf - 1); buf[sizeof buf - 1] = 0;
    for (char *t = strtok(buf, " "); t; t = strtok(NULL, " ")) push_word(t);
}

static unsigned hold_ms;

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s [--rate N] out.wav {--sweep|--demo|<allophone>...}\n", argv[0]);
        return 2;
    }
    /* --rate runs the output through the same resampler the firmware mixer
       uses, so its arithmetic can be measured here rather than on hardware. */
    if (!strcmp(argv[1], "--rate")) {
        out_rate = (uint32_t)atoi(argv[2]);
        argv += 2; argc -= 2;
        if (argc < 3) { fprintf(stderr, "need out.wav and content\n"); return 2; }
    }
    /* --hold renders the release tail as well, so candidates can be
       auditioned on a desktop instead of a flash cycle per guess. */
    if (argc > 2 && !strcmp(argv[1], "--hold")) {
        hold_ms = (unsigned)atoi(argv[2]);
        argv += 2; argc -= 2;
        if (argc < 3) { fprintf(stderr, "need out.wav and content\n"); return 2; }
    }
    sp0256_speak_init();
    sp0256_speak_set_hold_ms(hold_ms);

    if (!strcmp(argv[2], "--sweep")) {
        printf("allophone sweep, 0..63:\n");
        for (int i = 0; i < SP0256_ALLOPHONE_COUNT; i++) {
            printf("%2d %-4s%s", i, sp0256_al2_label(i), (i % 8 == 7) ? "\n" : " ");
            sp0256_speak_push((uint8_t)i);
            sp0256_speak_push(3);   /* PA4 between allophones */
        }
    } else if (!strcmp(argv[2], "--demo")) {
        push_list("HH1 EH LL OW PA4 PA4");                 /* hello        */
        push_list("LL AE MM BB1 DD2 AX PA3 SS PP IY KK2"); /* lambda speak */
        push_list("PA4 PA4 AE MM SS TT2 RR1 AE DD1");      /* amstrad      */
        push_list("PA4 SS IY PA2 PP IY PA2 SS IY");        /* c p c        */
    } else {
        for (int i = 2; i < argc; i++) if (!push_word(argv[i])) return 2;
    }

    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    wav_header(f, 0);

    uint32_t n = 0;
    uint32_t inc = (uint32_t)(((uint64_t)SP0256_SAMPLE_RATE << 16) / out_rate);
    while (!sp0256_speak_idle() && n < MAX_SAMPLES) {
        int16_t s = (out_rate == SP0256_SAMPLE_RATE)
                  ? sp0256_speak_next_sample()
                  : sp0256_rs_next(&rs, inc, sp0256_speak_next_sample);
        put16(f, (uint16_t)s); n++;
    }
    /* Past idle, so the hold is in the file. The chip is halted by now, and
       sp0256_speak_next_sample() is what decides when the tail ends. */
    {
        uint32_t extra = hold_ms * out_rate / 1000u + out_rate / 5u;
        for (uint32_t i = 0; i < extra && n < MAX_SAMPLES; i++) {
            int16_t s = (out_rate == SP0256_SAMPLE_RATE)
                      ? sp0256_speak_next_sample()
                      : sp0256_rs_next(&rs, inc, sp0256_speak_next_sample);
            put16(f, (uint16_t)s); n++;
        }
    }

    fseek(f, 0, SEEK_SET); wav_header(f, n); fclose(f);
    printf("\nwrote %s: %u samples, %.2f s at %d Hz\n",
           argv[1], n, (double)n / out_rate, out_rate);
    return 0;
}
