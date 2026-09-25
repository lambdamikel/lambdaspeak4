/* Feeds a byte stream through the LambdaSpeak protocol layer exactly as CPC
   software would -- polling the status byte before every write -- and renders
   the result to a WAV. Proves the &FBEE handshake without a CPC.
   LambdaSpeak 4, GPL-3.

   usage: cpc_stream out.wav E2 1B 07 2D 35        (hex, as the CPC would OUT)
          cpc_stream out.wav --hello
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ls4_proto.h"
#include "sp0256_speak.h"
#include "sp0256_rom.h"

static FILE *out;
static uint32_t nsamples;

static void put32(FILE *f, uint32_t v){ for (int i=0;i<4;i++) fputc((v>>(8*i))&255,f); }
static void put16(FILE *f, uint16_t v){ fputc(v&255,f); fputc((v>>8)&255,f); }

static void wav_header(uint32_t n)
{
    fwrite("RIFF",1,4,out); put32(out, 36 + n*2); fwrite("WAVE",1,4,out);
    fwrite("fmt ",1,4,out); put32(out,16); put16(out,1); put16(out,1);
    put32(out, SP0256_SAMPLE_RATE); put32(out, SP0256_SAMPLE_RATE*2);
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

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr,"usage: %s out.wav {--hello|<hex bytes>}\n",argv[0]); return 2; }

    static uint8_t stream[4096]; int n = 0;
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

    for (int i = 0; i < n; i++) {
        uint8_t b = stream[i];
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

    while (!sp0256_speak_idle() && nsamples < SP0256_SAMPLE_RATE * 60) tick();
    for (int i = 0; i < SP0256_SAMPLE_RATE / 5; i++) tick();   /* tail silence */

    printf("final: mode %d, status 0x%02X (%u), %u samples, %.2f s\n",
           ls4_proto_mode(), ls4_proto_status(), ls4_proto_status(),
           nsamples, (double)nsamples / SP0256_SAMPLE_RATE);

    fseek(out, 0, SEEK_SET); wav_header(nsamples); fclose(out);
    return 0;
}
