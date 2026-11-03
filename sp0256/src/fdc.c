/*  The disc controller on the bus -- the write half.  GPL-3.  See fdc.h. */
#include <stdio.h>
#include <string.h>
#include "fdc.h"
#include "upd765.h"

static upd765_t  the_fdc;
static uint8_t   enabled = 1;

/*  Counters, because the first question about a new device on this bus is
 *  always "did anything reach it at all", and the PlayCity fault is what
 *  taught that the device's own state cannot answer that question. */
static uint32_t  n_data, n_motor, n_cmd, n_reset, n_read;

/*  The last few commands, by opcode, for the report. A ring rather than a
 *  single value: AMSDOS issues SPECIFY, RECALIBRATE, SENSE INT, SEEK and
 *  READ ID in a burst at boot, and seeing the sequence is the whole point --
 *  a single "last command" would only ever show the last of them. */
/*  Big enough for a whole directory read, not just the boot handshake: a
 *  CAT is SPECIFY, RECALIBRATE, SENSE INT, then a READ ID and a READ DATA per
 *  directory sector. Twelve truncated it in the middle of the interesting
 *  part. */
#define SEEN_N 32
static uint8_t   seen[SEEN_N];
static uint8_t   seen_n, seen_at;

/*  Opcode names, masked to five bits as the controller masks them. The upper
 *  three bits are MT, MF and SK, which change what a command does but not
 *  which command it is. */
static const char *cmd_name(uint8_t op)
{
    switch (op & 0x1Fu) {
        case 0x03: return "SPECIFY";
        case 0x04: return "SENSE DRIVE";
        case 0x05: return "WRITE DATA";
        case 0x06: return "READ DATA";
        case 0x07: return "RECALIBRATE";
        case 0x08: return "SENSE INT";
        case 0x0A: return "READ ID";
        case 0x0D: return "FORMAT TRACK";
        case 0x0F: return "SEEK";
        default:   return "?";
    }
}

void fdc_init(void)
{
    /*  No disc, and that is the honest state: the image lives in PSRAM and
     *  nothing uploads one yet. A uPD765 with an empty drive is a defined
     *  thing -- RECALIBRATE then SENSE INT answers 28 00, Not Ready -- and
     *  upd765.c implements it, so the controller behaves correctly rather
     *  than undefinedly while the drive is empty. */
    upd765_reset(&the_fdc, NULL, 0);
    n_data = n_motor = n_cmd = n_reset = n_read = 0;
    seen_n = seen_at = 0;
}

void fdc_enable(int on) { enabled = (uint8_t)(on ? 1 : 0); }

void fdc_bus_reset(void)
{
    if (!enabled) return;
    n_reset++;
    upd765_reset(&the_fdc, NULL, 0);
}

void fdc_bus_read_seen(uint16_t addr)
{
    if (!enabled || addr != FDC_DATA) return;
    n_read++;
    /*  The byte is discarded: somebody else answered this read and we cannot
     *  see what they said. Calling through upd765_read() is the point --
     *  it advances the phase, steps the sector pointer and retires a result
     *  byte exactly as it would if we had served it. */
    (void)upd765_read(&the_fdc);
}

int fdc_bus_write(uint16_t addr, uint8_t data)
{
    if (!enabled) return 0;             /* let the address fall through */

    switch (addr) {
        case FDC_DATA:
            /*  Whether this byte is an opcode or a parameter is the
             *  controller's business, not ours -- it is counting down `want`.
             *  But the report wants the opcodes, and UPD_IDLE is exactly the
             *  state in which the next byte is one. Asking before the write
             *  rather than after, because the write is what changes it. */
            if (the_fdc.phase == UPD_IDLE) {
                seen[seen_at] = data;
                seen_at = (uint8_t)((seen_at + 1u) % SEEN_N);
                if (seen_n < SEEN_N) seen_n++;
                n_cmd++;
            }
            upd765_write(&the_fdc, data);
            n_data++;
            return 1;

        case FDC_MOTOR:
            upd765_motor(&the_fdc, data);
            n_motor++;
            return 1;

        default:
            return 0;
    }
}

void fdc_report(void)
{
    static const char *const phase[] = {
        "IDLE", "CMD", "EXEC READ", "EXEC WRITE", "EXEC FORMAT", "RESULT"
    };

    printf("-- fdc (writes only; reads are not answered yet) --\n");
    printf("emulation          : %s\n", enabled ? "on" : "off");
    printf("writes to &FB7F    : %u   of which commands: %u\n",
           (unsigned)n_data, (unsigned)n_cmd);
    printf("reads of &FB7F seen: %u   (answered by whoever else is on the "
           "bus; we follow the state)\n", (unsigned)n_read);
    printf("writes to &FA7E    : %u   motor now: %s\n",
           (unsigned)n_motor, the_fdc.motor ? "on" : "off");
    printf("peripheral resets  : %u\n", (unsigned)n_reset);
    printf("phase              : %s   msr would be %02x\n",
           phase[the_fdc.phase], upd765_msr(&the_fdc));
    printf("disc in the drive  : %s\n", the_fdc.disc ? "yes" : "no");

    /*  Zero writes is the one result worth calling out, because it is the
     *  PlayCity fault's signature and it looks identical to a machine that
     *  simply has not asked for a disc. */
    if (!n_data && !n_motor) {
        puts("nothing has reached it. If AMSDOS is present and a CAT was "
             "tried, check that fdc_is_write_port() is in the ISR's filter "
             "-- that is how PlayCity came out silent.");
        return;
    }

    printf("commands, oldest first (%u):\n ", (unsigned)seen_n);
    for (unsigned i = 0; i < seen_n; i++) {
        const unsigned k = (seen_at + SEEN_N - seen_n + i) % SEEN_N;
        printf(" %02x %-12s", seen[k], cmd_name(seen[k]));
        if ((i + 1) % 4 == 0 && i + 1 < seen_n) printf("\n ");
    }
    puts("");
}
