/* SP0256-AL2 emulation on RP2350 -- LambdaSpeak 4, stage 1.
   GPL-3.

   Audio out is 8-bit PWM on AUDIO_GPIO, intended for an RC filter into a
   PAM8403-style amplifier. A USB serial console lets you type allophones by
   name or number, so the emulation can be compared against a real SP0256-AL2
   without any CPC attached.

   There is no CPC bus interface yet -- that is stage 2. */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "sp0256_speak.h"
#include "sp0256_rom.h"
#include "audio_mix.h"
#include "ls4_proto.h"
#include "cpc_bus.h"

/* Audio sits above the bus pins. GP16 -- the obvious default -- is A8: the
   address bus runs GP8..GP23, so a PWM output there would fight the address
   buffer. RP2350B has 48 GPIO, so audio and everything else that is not the
   CPC bus lives from GP32 up. */
#ifndef AUDIO_GPIO
#define AUDIO_GPIO 32
#endif

static void say_list(const char *list)
{
    char buf[256];
    strncpy(buf, list, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    for (char *t = strtok(buf, " \t"); t; t = strtok(NULL, " \t")) {
        int a = (t[0] >= '0' && t[0] <= '9') ? atoi(t) : sp0256_al2_lookup(t);
        if (a < 0 || a >= SP0256_ALLOPHONE_COUNT) { printf("? %s\n", t); continue; }
        while (!sp0256_speak_push((uint8_t)a)) tight_loop_contents();
    }
}

static void print_help(void)
{
    printf("\nSP0256-AL2 emulation -- LambdaSpeak 4 stage 1\n"
           "  <allophones>  e.g. HH1 EH LL OW   (names or 0..63)\n"
           "  demo          a few test phrases\n"
           "  sweep         all 64 allophones in order\n"
           "  list          the allophone table\n"
           "  bus           CPC bus status\n"
           "  help\n> ");
}

int main(void)
{
    stdio_init_all();
    ls4_proto_reset();              /* also does sp0256_speak_init() */
    audio_mix_init(AUDIO_GPIO);
    cpc_bus_init();

    say_list("HH1 EH LL OW");          /* audible sign of life at power-up */

    char line[256];
    int n = 0;
    print_help();

    for (;;) {
        if (audio_mix_needs_fill()) audio_mix_fill();
        cpc_bus_poll();
        audio_mix_direct(ls4_proto_wants_direct_audio());

        int c = getchar_timeout_us(0);
        if (c == PICO_ERROR_TIMEOUT) continue;
        if (c == '\r' || c == '\n') {
            line[n] = 0;
            putchar('\n');
            if (!strcmp(line, "help")) print_help();
            else if (!strcmp(line, "demo")) {
                say_list("HH1 EH LL OW PA4 PA4");
                say_list("LL AE MM BB1 DD2 AX PA3 SS PP IY KK2");
                say_list("PA4 PA4 AE MM SS TT2 RR1 AE DD1");
                printf("> ");
            } else if (!strcmp(line, "sweep")) {
                for (int i = 0; i < SP0256_ALLOPHONE_COUNT; i++) {
                    while (!sp0256_speak_push((uint8_t)i)) {
                        if (audio_mix_needs_fill()) audio_mix_fill();
                    }
                    while (!sp0256_speak_push(3)) {
                        if (audio_mix_needs_fill()) audio_mix_fill();
                    }
                }
                printf("> ");
            } else if (!strcmp(line, "bus")) {
                printf("mode %d, status 0x%02X, %lu writes from the CPC\n",
                       ls4_proto_mode(), ls4_proto_status(),
                       (unsigned long)cpc_bus_writes());
                printf("> ");
            } else if (!strcmp(line, "list")) {
                for (int i = 0; i < SP0256_ALLOPHONE_COUNT; i++)
                    printf("%2d %-4s%s", i, sp0256_al2_label(i), (i % 8 == 7) ? "\n" : " ");
                printf("> ");
            } else if (n) { say_list(line); printf("> "); }
            else printf("> ");
            n = 0;
        } else if (c == 8 || c == 127) {
            if (n) { n--; printf("\b \b"); }
        } else if (n < (int)sizeof line - 1 && c >= 32) {
            line[n++] = (char)toupper(c);
            putchar(c);
        }
    }
}
