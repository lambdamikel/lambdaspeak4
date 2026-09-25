/* Renders LambdaDrum to a WAV, driven through the protocol layer exactly as
   CPC software would drive it -- zero separators and all.
   LambdaSpeak 4, GPL-3.

   usage: drum_demo out.wav [--legacy|--hz|--notes|--scale|--midi|--pitch]
                            [--rate HZ]

   The kit is synthesised here rather than loaded, so the demo needs no
   sample disk. Everything else is the real path. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ls4_proto.h"
#include "lambdadrum.h"
#include "ls4_serial_mode.h"

#define KIT_RATE  16000u       /* what the kit is "recorded" at */
static unsigned OUT_RATE = 22050;   /* --rate overrides */

static FILE *out;
static uint32_t nsamples;

static void put32(FILE *f,uint32_t v){for(int i=0;i<4;i++)fputc((v>>(8*i))&255,f);}
static void put16(FILE *f,uint16_t v){fputc(v&255,f);fputc((v>>8)&255,f);}
static void wav_header(uint32_t n)
{
    fwrite("RIFF",1,4,out); put32(out,36+n*2); fwrite("WAVE",1,4,out);
    fwrite("fmt ",1,4,out); put32(out,16); put16(out,1); put16(out,1);
    put32(out,OUT_RATE); put32(out,OUT_RATE*2); put16(out,2); put16(out,16);
    fwrite("data",1,4,out); put32(out,n*2);
}

/* --- a kit, written into the store as unsigned 8-bit with 127 as silence --- */

static uint8_t page_buf[64 * LD_PAGE_BYTES];

static void store(uint8_t start_page, const uint8_t *d, uint32_t n)
{
    ld_store_write((uint32_t)start_page * LD_PAGE_BYTES, d, n);
}

static uint32_t pages_for(uint32_t bytes)
{
    return (bytes + LD_PAGE_BYTES - 1) / LD_PAGE_BYTES;
}

/* Each generator fills page_buf and returns the page count, padding the tail
   with 127 the way a part-used page was padded on the EEPROM. */
static uint32_t gen(uint32_t ms, double (*f)(double t, double env))
{
    uint32_t n = KIT_RATE * ms / 1000, i, pad = pages_for(n) * LD_PAGE_BYTES;
    for (i = 0; i < n; i++) {
        double t   = (double)i / KIT_RATE;
        double env = pow(1.0 - (double)i / n, 2.2);
        double v   = f(t, env);
        int    s   = 127 + (int)lrint(v * 120.0);
        page_buf[i] = (uint8_t)(s < 0 ? 0 : (s > 254 ? 254 : s));
    }
    memset(page_buf + n, 127, pad - n);
    return pages_for(n);
}

static double f_kick(double t,double e){ return sin(2*M_PI*(45+80*exp(-t*38))*t)*e; }
static double f_snare(double t,double e){
    return (0.6*((double)rand()/RAND_MAX*2-1) + 0.4*sin(2*M_PI*185*t))*e;
}
static double f_hat(double t,double e){ return ((double)rand()/RAND_MAX*2-1)*e*e; }
static double f_tom(double t,double e){ return sin(2*M_PI*(95+70*exp(-t*22))*t)*e; }
/* A pitched voice for note mode: a few harmonics, so a scale is audible. */
static double f_tone(double t,double e){
    return (sin(2*M_PI*261.63*t) + 0.4*sin(2*M_PI*523.26*t)
                                 + 0.2*sin(2*M_PI*784.9*t)) * e / 1.6;
}

enum { P_KICK = 1, P_SNARE = 8, P_HAT = 16, P_TOM = 20, P_TONE = 32 };
static uint8_t n_kick, n_snare, n_hat, n_tom, n_tone;

static void build_kit(void)
{
    n_kick  = (uint8_t)gen(180, f_kick);  store(P_KICK,  page_buf, n_kick  * LD_PAGE_BYTES);
    n_snare = (uint8_t)gen(150, f_snare); store(P_SNARE, page_buf, n_snare * LD_PAGE_BYTES);
    n_hat   = (uint8_t)gen(60,  f_hat);   store(P_HAT,   page_buf, n_hat   * LD_PAGE_BYTES);
    n_tom   = (uint8_t)gen(200, f_tom);   store(P_TOM,   page_buf, n_tom   * LD_PAGE_BYTES);
    n_tone  = (uint8_t)gen(400, f_tone);  store(P_TONE,  page_buf, n_tone  * LD_PAGE_BYTES);
}

/* --- a MIDI keyboard, as far as the serial backend is concerned ---------- */

static uint8_t midi_q[4096];
static unsigned midi_head, midi_tail;

int ls4_serial_read(uint8_t *b)
{
    if (midi_head == midi_tail) return 0;
    *b = midi_q[midi_tail++ % sizeof midi_q];
    return 1;
}
static void midi_push(uint8_t b) { midi_q[midi_head++ % sizeof midi_q] = b; }
static void note_on(uint8_t ch, uint8_t note, uint8_t vel)
{
    midi_push((uint8_t)(0x90u | (ch & 0x0Fu))); midi_push(note); midi_push(vel);
}

/* --- the wire: every parameter byte preceded by a 0 --- */

static void cmd(uint8_t ch, uint8_t a, uint8_t b, uint8_t c)
{
    ls4_proto_write(0); ls4_proto_write(ch);
    ls4_proto_write(0); ls4_proto_write(a);
    ls4_proto_write(0); ls4_proto_write(b);
    ls4_proto_write(0); ls4_proto_write(c);
}

static void render_ms(uint32_t ms)
{
    uint32_t n = OUT_RATE * ms / 1000, i;
    for (i = 0; i < n; i++) { put16(out, (uint16_t)ls4_proto_drum_sample()); nsamples++; }
}

/* --- what the pitch modes can and cannot reach --- */

static void pitch_report(void)
{
    printf("A chromatic octave from the 16 kHz kit sample, C4 up to C5.\n");
    printf("Legacy `speed` can only land on 2500000/n, so it misses:\n\n");
    printf("  note  wanted Hz   speed  legacy Hz  error   note mode  error\n");
    for (int n = 0; n <= 12; n++) {
        double want = KIT_RATE * pow(2.0, n / 12.0);
        int    sp   = (int)lrint(2500000.0 / want);
        if (sp < 1) sp = 1;
        double got  = 2500000.0 / sp;

        ld_trigger_note(0, 0, (uint8_t)(60 + n), 255);
        double nm = (double)ld_voice_rate(0);
        ld_stop_all();

        printf("  %-5d %9.1f   %4d  %9.1f  %+6.1fc  %9.1f  %+6.2fc\n",
               60 + n, want, sp, got, 1200 * log2(got / want),
               nm, 1200 * log2(nm / want));
    }
    printf("\nA semitone is 100 cents. The legacy error grows with pitch,\n"
           "because 2500000/n thins out as n falls:\n\n");
    printf("  octave above the root   worst legacy error\n");
    for (int oct = 0; oct < 5; oct++) {
        double worst = 0;
        for (int n = oct * 12; n < oct * 12 + 12; n++) {
            double want = KIT_RATE * pow(2.0, n / 12.0);
            int    sp   = (int)lrint(2500000.0 / want);
            if (sp < 1) sp = 1;
            double e = 1200 * log2((2500000.0 / sp) / want);
            if (fabs(e) > fabs(worst)) worst = e;
        }
        printf("  %-22d %+6.1f cents%s\n", oct, worst,
               fabs(worst) > 100 ? "   -- the wrong note" :
               fabs(worst) > 50  ? "   -- audibly out" : "");
    }
    printf("\nNote mode stays inside a tenth of a cent everywhere.\n");
}

int main(int argc, char **argv)
{
    const char *what = argc > 2 ? argv[2] : "--legacy";
    for (int i = 2; i < argc - 1; i++)
        if (!strcmp(argv[i], "--rate")) { OUT_RATE = (unsigned)atoi(argv[i+1]); what = argv[2]; }
    if (argc < 2) { fprintf(stderr,"usage: %s out.wav [--legacy|--hz|--notes|--pitch]\n",argv[0]); return 2; }

    ld_init(OUT_RATE);
    ls4_proto_reset();
    build_kit();

    /* Note mode needs to know what the samples are; raw pages cannot say. */
    ld_sample_t tone = { P_TONE, n_tone, KIT_RATE, 60 };   /* sounds C4 at 16 kHz */
    ld_sample_t kick = { P_KICK, n_kick, KIT_RATE, 60 };
    ld_set_sample(0, &tone);
    ld_set_sample(1, &kick);

    if (!strcmp(what, "--pitch")) { pitch_report(); return 0; }

    out = fopen(argv[1], "wb");
    if (!out) { perror(argv[1]); return 1; }
    wav_header(0);

    if (!strcmp(what, "--midi")) {
        /* Serial mode, MIDI baud, realtime monitor -- which is all it takes.
           The MIDI channel picks the sample, so channel 1 on a keyboard --
           0 on the wire -- plays sample 1, and channel 2 plays sample 2. */
        printf("&F1, then &FF 30 6 (31250 baud), then &FF 50 (realtime)\n");
        ls4_proto_write(LS4_CB_SERIAL);
        ls4_proto_write(0xFF); ls4_proto_write(30); ls4_proto_write(6);
        ls4_proto_write(0xFF); ls4_proto_write(50);

        static const uint8_t tune[] = { 60,64,67,72,67,64,60,62,65,69,65,62 };
        for (unsigned i = 0; i < sizeof tune; i++) {
            note_on(0, tune[i], (uint8_t)(70 + (i % 3) * 20));   /* sample 1 */
            if (i % 2 == 0) note_on(1, 60, 100);                 /* sample 2 */
            ls4_proto_tick(i * 1000u);        /* drains the UART into the mix */
            render_ms(200);
        }
        /* A chord straight from the keyboard. */
        note_on(0, 60, 90); note_on(0, 64, 90); note_on(0, 67, 90);
        ls4_proto_tick(99000);
        render_ms(1200);
    } else if (!strcmp(what, "--scale")) {
        /* The same rising scale twice: first with the legacy speed byte
           rounded to the nearest reachable value, then through note mode.
           Four octaves, because that is where 2500000/n gives up. */
        printf("scale: legacy speed, then note mode, four octaves\n");
        for (int pass = 0; pass < 2; pass++) {
            if (pass == 0) ls4_proto_write(0xFD);      /* legacy, 4 channels */
            else           ls4_proto_write(LS4_CB_DRUM_NOTE);
            for (int n = 0; n <= 48; n += 2) {
                if (pass == 0) {
                    double want = KIT_RATE * pow(2.0, n / 12.0);
                    int    sp   = (int)lrint(2500000.0 / want);
                    if (sp < 1) sp = 1;
                    cmd((uint8_t)(n / 2 % 4 + 1), P_TONE, n_tone, (uint8_t)sp);
                } else {
                    cmd((uint8_t)(n / 2 % 6 + 1), 1, (uint8_t)(60 + n), 200);
                }
                render_ms(150);
            }
            render_ms(500);
        }
    } else if (!strcmp(what, "--notes")) {
        /* &B8: eight voices, pitched from the sample table. */
        printf("control &B8 -> note mode, %u voices\n", LD_MAX_VOICES);
        ls4_proto_write(LS4_CB_DRUM_NOTE);
        static const uint8_t tune[] = { 60,62,64,65,67,69,71,72, 72,71,69,67,65,64,62,60 };
        for (unsigned i = 0; i < sizeof tune; i++) {
            cmd((uint8_t)(i % 6 + 1), 1, tune[i], 200);  /* sample 1, round-robin */
            render_ms(180);
        }
        /* A chord, to show the voices really are independent. */
        cmd(1, 1, 60, 160); cmd(2, 1, 64, 160); cmd(3, 1, 67, 160); cmd(4, 1, 72, 160);
        render_ms(900);
    } else {
        int legacy = strcmp(what, "--hz") != 0;
        /* speed 156 is 16026 Hz, the closest the legacy series gets to the
           kit's 16000; the calibrated byte 128 is exactly 16000. */
        uint8_t rate = legacy ? 156 : 128;
        printf("control &%02X -> %s, 4 channels, rate byte %u (%u Hz)\n",
               legacy ? 0xFD : 0xB3, legacy ? "legacy speed" : "calibrated Hz",
               rate, legacy ? 2500000u/156u : 128u*125u);
        ls4_proto_write(legacy ? 0xFD : 0xB3);

        /* Sixteen steps of a pattern, two bars. */
        static const char *pat_k = "x...x...x...x..x";
        static const char *pat_s = "....x.......x...";
        static const char *pat_h = "x.x.x.x.x.x.x.x.";
        static const char *pat_t = "..........x.....";
        for (int bar = 0; bar < 2; bar++)
            for (int i = 0; i < 16; i++) {
                if (pat_k[i] == 'x') cmd(1, P_KICK,  n_kick,  rate);
                if (pat_s[i] == 'x') cmd(2, P_SNARE, n_snare, rate);
                if (pat_h[i] == 'x') cmd(3, P_HAT,   n_hat,   rate);
                if (pat_t[i] == 'x') cmd(4, P_TOM,   n_tom,   rate);
                render_ms(125);
            }
    }

    render_ms(300);
    printf("%u samples, %.2f s at %u Hz\n", nsamples, (double)nsamples/OUT_RATE, OUT_RATE);
    fseek(out,0,SEEK_SET); wav_header(nsamples); fclose(out);
    return 0;
}
