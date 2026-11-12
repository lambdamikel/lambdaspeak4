/* What do the NRL rules make of this? -- LambdaSpeak 4, GPL-3.
   The |SAYSPO engine, on the host, with no CPC involved.

     ./say_rules "THIS IS THE NAVY TEXT TO SPEECH"
     ./say_rules -x HEAD LIVE BROUGHT     # without the exception table
     ./say_rules -l                       # list the respellings

   -x is the one that matters: a ruleset that gets HI right with the exception
   table off is not the NRL ruleset. It is documented to read it as "hih", and
   this does. (HEAD it reads right on its own -- nrl.c, the exceptions.) */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "nrl.h"
#include "sp0256_rom.h"

int main(int argc, char **argv)
{
    int i = 1;
    for (; i < argc; i++) {
        if (!strcmp(argv[i], "-x")) nrl_set_exceptions(0);
        else if (!strcmp(argv[i], "-l")) {
            printf("%d measured respellings:\n", nrl_exception_count());
            for (int k = 0; k < nrl_exception_count(); k++)
                printf("  %-12s -> %s\n", nrl_exception_word(k), nrl_exception_said(k));
            return 0;
        } else break;
    }
    if (i >= argc) { fprintf(stderr, "usage: say_rules [-x] [-l] text...\n"); return 1; }

    char joined[512] = {0};
    for (int a = i; a < argc; a++) {
        if (joined[0]) strncat(joined, " ", sizeof joined - strlen(joined) - 1);
        strncat(joined, argv[a], sizeof joined - strlen(joined) - 1);
    }

    char arpa[1024];
    nrl_text_to_arpa(joined, arpa, sizeof arpa);
    uint8_t allo[512];
    const size_t n = nrl_text_to_al2(joined, allo, sizeof allo);

    printf("%s\n  arpa: %s\n  al2 : ", joined, arpa);
    for (size_t k = 0; k < n; k++)
        printf("%s%s", sp0256_al2_label(allo[k]), k + 1 < n ? " " : "\n");
    return 0;
}
