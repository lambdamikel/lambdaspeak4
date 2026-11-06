/* |GETSPO over the protocol, on the host.  LambdaSpeak 4, GPL-3.
 *
 * Drives ls4_proto exactly as a CPC would -- control byte, text, carriage
 * return, then one read per byte -- and prints what comes back. The point is
 * to check the protocol path, not the rules: say_rules already exercises
 * those, and this must agree with it.
 */
#include <stdio.h>
#include <string.h>
#include "ls4_proto.h"
#include "allophone_map.h"

static void send(const char *s)
{
    for (; *s; s++) ls4_proto_write((uint8_t)*s);
    ls4_proto_write(13);                 /* the carriage return acts on it */
}

int main(int argc, char **argv)
{
    const char *text = argc > 1 ? argv[1] : "HELLO MICHAEL";
    uint8_t n, i;

    ls4_proto_reset();
    ls4_proto_write(LS4_CB_SSA1_SP0);    /* any SP0256 mode will do */

    ls4_proto_write(LS4_CB_EXT);         /* &D0 &41 0: hand them back */
    ls4_proto_write(LS4_X_GETSPO);
    ls4_proto_write(0);
    send(text);

    /*  Poll for the sync byte, then the count. Every read advances the card
        by one byte once the reply is ready, and returns the status without
        advancing anything before then -- so this needs no timing at all. */
    {
        int guard = 0;
        while (ls4_proto_status() != 0xAA && ++guard < 100) ls4_proto_read_event();
        if (guard >= 100) { puts("no sync -- the card never answered"); return 1; }
    }
    ls4_proto_read_event();              /* consume the sync */
    n = ls4_proto_status();
    ls4_proto_read_event();
    printf("\"%s\"\n  %u allophones:", text, n);

    for (i = 0; i < n; i++) {
        const uint8_t a = ls4_proto_status();
        ls4_proto_read_event();
        printf(" %s", ls4_allophones[a & 63].name);
    }
    putchar('\n');

    if (ls4_proto_read_pending())
        puts("  ERROR: the card still thinks a read is in progress");
    else
        puts("  stream closed cleanly");
    return 0;
}
