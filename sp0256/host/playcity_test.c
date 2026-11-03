/*  Does the PlayCity decode work when driven the way Arkos drives it?  GPL-3.
 *
 *  Not by calling psg_write() directly -- that would test the chip twice and
 *  the decode not at all. Everything here goes through playcity_write() at a
 *  port address, exactly as the bus dispatch will hand it over, including
 *  the `dec b` trick that makes select and write one apart.
 */
#include <stdio.h>
#include <string.h>
#include "playcity.h"

static int fails, checks;

static void ok(const char *what, int cond, const char *detail)
{
    checks++;
    if (!cond) fails++;
    printf("  %-50s %-14s %s\n", what, detail, cond ? "ok" : "*** WRONG ***");
}

/*  ld bc,#F988 : out (c),h : dec b : out (c),l  -- the real sequence. */
static void reg_left(playcity_t *pc, uint8_t r, uint8_t v)
{
    playcity_write(pc, 0xF988u, r);
    playcity_write(pc, 0xF888u, v);     /* dec b */
}
static void reg_right(playcity_t *pc, uint8_t r, uint8_t v)
{
    playcity_write(pc, 0xF984u, r);
    playcity_write(pc, 0xF884u, v);
}

static double measure(playcity_t *pc, unsigned rate, double secs)
{
    const unsigned n = (unsigned)(rate * secs);
    unsigned i, edges = 0;
    int prev = 0;
    for (i = 0; i < n; i++) {
        int s = playcity_sample(pc) > 1000 ? 1 : 0;
        if (s && !prev) edges++;
        prev = s;
    }
    return edges / secs;
}

static void tone(playcity_t *pc, int left, unsigned period)
{
    void (*w)(playcity_t *, uint8_t, uint8_t) = left ? reg_left : reg_right;
    w(pc, 0, (uint8_t)(period & 0xFF));
    w(pc, 1, (uint8_t)((period >> 8) & 0x0F));
    w(pc, 7, 0x3E);                      /* tone A only */
    w(pc, 8, 15);
}

int main(void)
{
    const unsigned RATE = 192000;
    playcity_t pc;
    char buf[32];

    puts("PlayCity, driven through its ports:");

    /*  Out of reset the clock is 2 MHz, so a CPC tune plays an octave high
     *  until the CTC is programmed. That is the Atari ST sound, and it is
     *  the single most audible thing this decode can get wrong. */
    playcity_reset(&pc, RATE);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("left PSG at the 2 MHz power-up clock (an octave high)",
       measure(&pc, RATE, 0.5) > 500.0 && measure(&pc, RATE, 0.5) < 545.0, buf);

    /*  ld bc,#F880 / ld hl,#7F01 / out (c),h / out (c),l -- Arkos's own
     *  clock sequence, which should drop it to the CPC's 1 MHz. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x7F);
    playcity_write(&pc, 0xF880u, 0x01);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("after the CTC clock sequence, middle C",
       measure(&pc, RATE, 0.5) > 255.0 && measure(&pc, RATE, 0.5) < 268.0, buf);

    /*  **ReSeT #10's own sequence.** The PlayCity music disc writes $77, not
     *  the $7F of the Arkos example: a CTC control word (bit 0) saying a time
     *  constant follows (bit 2), without CLK_TRIGGER. A decode that matched
     *  the literal $7F ignored this and played the entire disc an octave out.
     *  Constant 4 is the ZX clock its own source comments ask for. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x77);
    playcity_write(&pc, 0xF880u, 0x04);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("ReSeT #10's $77/$04 selects the ZX clock (457 Hz)",
       measure(&pc, RATE, 0.5) > 448.0 && measure(&pc, RATE, 0.5) < 468.0, buf);

    /*  Bit 0 clear is an interrupt VECTOR, not a control word, and must not
     *  arm the constant -- otherwise the byte after any vector write becomes
     *  a clock change. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x00);
    playcity_write(&pc, 0xF880u, 0x04);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("a vector write does not arm the constant",
       measure(&pc, RATE, 0.5) > 500.0, buf);

    /*  A control word with bit 2 clear says no constant follows. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x03);
    playcity_write(&pc, 0xF880u, 0x04);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("a control word without CONSTANT does not arm either",
       measure(&pc, RATE, 0.5) > 500.0, buf);

    /*  A lone $01 to &F880 without the $7F in front must do nothing: the
     *  CTC needs the clock generator selected first, and a decode that took
     *  any byte as a clock index would be reprogrammed by ordinary CTC
     *  traffic. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x01);
    tone(&pc, 1, 239);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("a bare $01 does not change the clock",
       measure(&pc, RATE, 0.5) > 500.0, buf);

    /*  Both PSGs are independent and both reach the mix. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x7F); playcity_write(&pc, 0xF880u, 0x01);
    tone(&pc, 0, 142);
    snprintf(buf, sizeof buf, "%.0f Hz", measure(&pc, RATE, 0.5));
    ok("right PSG plays too, and independently",
       measure(&pc, RATE, 0.5) > 433.0 && measure(&pc, RATE, 0.5) < 448.0, buf);

    /*  &F8FF is a soft reset -- and it is also the CPC's generic peripheral
     *  reset, which AMSDOS writes once at boot. It must silence the PSGs and
     *  put the clock back to 2 MHz. */
    playcity_reset(&pc, RATE);
    playcity_write(&pc, 0xF880u, 0x7F); playcity_write(&pc, 0xF880u, 0x01);
    tone(&pc, 1, 239);
    playcity_write(&pc, 0xF8FFu, 0x00);
    {
        unsigned i, loud = 0;
        for (i = 0; i < RATE / 10; i++) if (playcity_sample(&pc) > 1000) loud++;
        snprintf(buf, sizeof buf, "%u loud", loud);
        ok("&F8FF resets both PSGs to silence", loud == 0, buf);
    }

    /*  Addresses that are not ours must be refused, so the bus dispatch
     *  keeps looking. &FBEE is the card's own port and &FFxx is Amdrum: a
     *  decode that swallowed either would break something that works. */
    playcity_reset(&pc, RATE);
    ok("&FBEE is not PlayCity's", !playcity_write(&pc, 0xFBEEu, 0x55), "refused");
    ok("&FF00 (Amdrum) is not PlayCity's", !playcity_write(&pc, 0xFF00u, 0x55), "refused");
    ok("&F881 (CTC ch 1, the NMI one) is not claimed",
       !playcity_write(&pc, 0xF881u, 0x55), "refused");

    /*  And nothing should look active on a machine where no PlayCity
     *  software has run, so the mixer can skip it entirely. */
    playcity_reset(&pc, RATE);
    ok("silent card reports inactive", !playcity_active(&pc), "inactive");
    playcity_write(&pc, 0xF8FFu, 0x00);
    ok("the boot peripheral reset alone does not look like use",
       !playcity_active(&pc), "still inactive");
    reg_left(&pc, 8, 15);
    ok("a register write does make it active", playcity_active(&pc), "active");

    printf("\n%d checks, %d failures -- %s\n", checks, fails,
           fails ? "*** FAILED ***" : "the decode holds");
    return fails ? 1 : 0;
}
