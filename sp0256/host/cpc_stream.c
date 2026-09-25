/* Feeds a byte stream through the LambdaSpeak protocol layer exactly as CPC
   software would -- polling the status byte before every write -- and renders
   the result to a WAV. Proves the &FBEE handshake without a CPC.
   LambdaSpeak 4, GPL-3.

   usage: cpc_stream out.wav E2 1B 07 2D 35        (hex, as the CPC would OUT)
          cpc_stream out.wav --hello
          cpc_stream out.wav --amdrum                (&E3, then PCM to &FFxx)
          cpc_stream out.wav --emu                   (&ED, allophones to DECtalk)

   In the &ED / &EC modes there is no audio here, because DECtalk is not part
   of the host build: what those modes produce is a phoneme line, which is
   printed so the mapping can be checked without hardware.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "ls4_proto.h"
#include "sp0256_speak.h"
#include "sp0256_rom.h"

static FILE *out;
static uint32_t nsamples;
static uint32_t out_rate = SP0256_SAMPLE_RATE;

/* Amdrum rate on a real CPC is whatever the Z80 loop achieves; this is a
   typical figure, used only so the WAV has a sensible playback rate. */
#define AMDRUM_RATE 15625

static void put32(FILE *f, uint32_t v){ for (int i=0;i<4;i++) fputc((v>>(8*i))&255,f); }
static void put16(FILE *f, uint16_t v){ fputc(v&255,f); fputc((v>>8)&255,f); }

static void wav_header(uint32_t n)
{
    uint32_t rate = out_rate;
    fwrite("RIFF",1,4,out); put32(out, 36 + n*2); fwrite("WAVE",1,4,out);
    fwrite("fmt ",1,4,out); put32(out,16); put16(out,1); put16(out,1);
    put32(out, rate); put32(out, rate*2);
    put16(out,2); put16(out,16);
    fwrite("data",1,4,out); put32(out, n*2);
}

static void tick(void)   /* one audio sample -- what the hardware does in DMA */
{
    put16(out, (uint16_t)sp0256_speak_next_sample());
    nsamples++;
}

/* The poll a CPC driver does: wait until the device can take another byte.
   SSA-1 watches /LRQ in bit 6, DK'tronics in bit 7; low means "can accept". */
static int can_accept(void)
{
    uint8_t s = ls4_proto_status();
    return ls4_proto_mode() == LS4_MODE_DK_SP0 ? !(s & 0x80) : !(s & 0x40);
}

/* Overrides the weak stub in ls4_proto.c: on hardware this goes to DECtalk on
   core 1, here it is printed, which is the whole point of --emu. */
int ls4_speak_line(const char *t)
{
    printf("  DECtalk <- %s\n", t);
    return 1;
}

/* Overrides the weak stub in ls4_proto.c: on hardware this drives the PWM,
   here it lands in the WAV -- the same routing, checked without a CPC. */
void ls4_audio_sample(uint8_t level)
{
    put16(out, (uint16_t)(int16_t)((int)level - 128) << 8);
    nsamples++;
}

static void amdrum_demo(void)
{
    /* A stray &FFxx write outside Amdrum mode must not reach the audio path,
       or another card's traffic on that port would corrupt speech. */
    for (int i = 0; i < 100; i++) ls4_proto_amdrum(200);
    printf("  %u samples from &FFxx before entering Amdrum (want 0)\n", nsamples);

    printf("  control &E3 -> Amdrum\n");
    ls4_proto_write(0xE3);
    printf("  mode %d, direct audio %d\n",
           ls4_proto_mode(), ls4_proto_wants_direct_audio());

    /* A tone, then a decaying noise burst: PCM the CPC would have streamed. */
    for (int i = 0; i < AMDRUM_RATE * 2 / 5; i++) {
        double t = (double)i / AMDRUM_RATE;
        ls4_proto_amdrum((uint8_t)(128 + 100 * sin(2 * M_PI * 440 * t)));
    }
    for (int i = 0; i < AMDRUM_RATE / 4; i++) {
        double env = 1.0 - (double)i / (AMDRUM_RATE / 4);
        ls4_proto_amdrum((uint8_t)(128 + (rand() % 200 - 100) * env * env));
    }
    for (int i = 0; i < AMDRUM_RATE / 10; i++) ls4_proto_amdrum(128);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr,"usage: %s out.wav {--hello|<hex bytes>}\n",argv[0]); return 2; }

    static uint8_t stream[4096]; int n = 0;
    int amdrum = !strcmp(argv[2], "--amdrum");
    int emu    = !strcmp(argv[2], "--emu");
    if (amdrum) out_rate = AMDRUM_RATE;

    if (emu) {
        /* &ED, then "hello world" and "a clear anchor" as an SSA-1 driver
           would send them: PA4 between words, PA5 to end the utterance. */
        const uint8_t s1[] = { 0xED, 27,7,45,53, 3, 46,14,45,21, 4,
                               0x0F, 3, 42,45,60, 3, 26,44,42,51, 4 };
        memcpy(stream, s1, sizeof s1); n = sizeof s1;
    }

    if (!strcmp(argv[2], "--hello")) {
        const uint8_t hello[] = { 0xE2, 27, 7, 45, 53, 3, 3 }; /* &E2 HH1 EH LL OW PA4 PA4 */
        memcpy(stream, hello, sizeof hello); n = sizeof hello;
    } else {
        for (int i = 2; i < argc && n < (int)sizeof stream; i++)
            stream[n++] = (uint8_t)strtol(argv[i], NULL, 16);
    }

    out = fopen(argv[1], "wb");
    if (!out) { perror(argv[1]); return 1; }
    wav_header(0);

    ls4_proto_reset();
    printf("reset -> mode %d, status 0x%02X (%u)\n",
           ls4_proto_mode(), ls4_proto_status(), ls4_proto_status());

    if (amdrum) {
        amdrum_demo();
        printf("final: mode %d, %u samples, %.2f s at %u Hz\n",
               ls4_proto_mode(), nsamples, (double)nsamples / out_rate, out_rate);
        fseek(out, 0, SEEK_SET); wav_header(nsamples); fclose(out);
        return 0;
    }

    for (int i = 0; i < n; i++) {
        uint8_t b = stream[i];
        if (emu) {
            if (b < 0x80) printf("  %2d: write %3u (%s)\n", i, b,
                                 ls4_allophones[b & 0x3F].name);
            else          printf("  %2d: control &%02X\n", i, b);
            ls4_proto_write(b);
            continue;
        }
        if (b < 0x80) {                       /* content: honour the handshake */
            long guard = 0;
            while (!can_accept()) {
                tick();
                if (++guard > SP0256_SAMPLE_RATE * 10) {
                    fprintf(stderr, "DEADLOCK: device never accepted byte %d\n", i);
                    return 1;
                }
            }
            printf("  %2d: write %3u (%-4s) status 0x%02X\n", i, b,
                   sp0256_al2_label(b & 0x3F), ls4_proto_status());
        } else {
            printf("  %2d: control &%02X\n", i, b);
        }
        ls4_proto_write(b);
    }

    if (emu) {
        /* Two ticks past the flush delay: the first stamps the last write,
           the second finds the stream quiet and speaks. */
        ls4_proto_tick(0);
        ls4_proto_tick(1000);
        printf("final: mode %d, status 0x%02X (%u)\n",
               ls4_proto_mode(), ls4_proto_status(), ls4_proto_status());
        fseek(out, 0, SEEK_SET); wav_header(nsamples); fclose(out);
        return 0;
    }

    while (!sp0256_speak_idle() && nsamples < SP0256_SAMPLE_RATE * 60) tick();
    for (int i = 0; i < SP0256_SAMPLE_RATE / 5; i++) tick();   /* tail silence */

    printf("final: mode %d, status 0x%02X (%u), %u samples, %.2f s\n",
           ls4_proto_mode(), ls4_proto_status(), ls4_proto_status(),
           nsamples, (double)nsamples / SP0256_SAMPLE_RATE);

    fseek(out, 0, SEEK_SET); wav_header(nsamples); fclose(out);
    return 0;
}
