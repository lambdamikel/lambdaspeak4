/* allo2dec -- turn an SP0256-AL2 allophone stream into a DECtalk phoneme
   body, so the &ED / &EC mapping can be inspected and rendered on a PC.
   LambdaSpeak 4, GPL-3.

   Allophones are given by mnemonic or by number:
       ./allo2dec HH1 EH LL OW PA4 WW RR1 LL DD1
       ./allo2dec --timing full 0x1B 0x07 0x2D 0x35
   With --list it prints the whole table instead. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/allophone_map.h"

static int lookup(const char *s) {
    int i;
    char *end;
    long v;
    for (i = 0; i < 64; i++)
        if (!strcasecmp(s, ls4_allophones[i].name)) return i;
    v = strtol(s, &end, 0);
    if (*s && !*end && v >= 0 && v < 64) return (int)v;
    return -1;
}

int main(int argc, char **argv) {
    uint8_t  allo[512];
    size_t   n = 0;
    char     body[8192];
    ls4_allo_timing_t timing = LS4_ALLO_TIMING_PAUSES;
    int      i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--list")) {
            printf("%-4s %-5s %-9s %-5s %8s  %s\n",
                   "code", "name", "example", "dec", "ms", "class");
            for (n = 0; n < 64; n++) {
                const ls4_allophone_t *a = &ls4_allophones[n];
                printf("0x%02zX %-5s %-9s %-5s %6u.%u  %s\n",
                       n, a->name, a->word, a->dec, a->tms / 10, a->tms % 10,
                       a->cls == LS4_ALLO_PAUSE ? "pause" :
                       a->cls == LS4_ALLO_VOWEL ? "vowel" : "cons");
            }
            return 0;
        }
        if (!strcmp(argv[i], "--timing") && i + 1 < argc) {
            const char *t = argv[++i];
            timing = !strcmp(t, "none") ? LS4_ALLO_TIMING_NONE
                   : !strcmp(t, "full") ? LS4_ALLO_TIMING_FULL
                                        : LS4_ALLO_TIMING_PAUSES;
            continue;
        }
        {
            int c = lookup(argv[i]);
            if (c < 0) { fprintf(stderr, "unknown allophone: %s\n", argv[i]); return 1; }
            if (n < sizeof allo) allo[n++] = (uint8_t)c;
        }
    }

    if (!n) { fprintf(stderr, "usage: allo2dec [--timing none|pauses|full] ALLO...\n"
                              "       allo2dec --list\n"); return 1; }

    if (ls4_allo_to_dectalk(allo, n, body, sizeof body, timing) >= sizeof body) {
        fprintf(stderr, "output truncated\n");
        return 1;
    }
    printf("[:phone arpa speak on][%s]\n", body);
    return 0;
}
