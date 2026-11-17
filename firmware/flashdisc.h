/*  Flash discs: a library of disc images in the card's flash.  GPL-3.
 *
 *  The drive's disc lives in PSRAM, which is fast and survives a reflash
 *  but not a power cut. This keeps up to 54 discs in flash, which survives
 *  everything, and moves them in and out of the drive on request:
 *
 *      |LOADFLASHDISC,n    flash disc n into the drive
 *      |SAVEFLASHDISC,n    the drive's disc into slot n
 *      |FLASHDISC          the drive's disc back into the slot it came from
 *
 *  See flashdisc.c for the layout and docs/disc-emulation.md for the why.
 */
#ifndef FLASHDISC_H
#define FLASHDISC_H

#include <stdint.h>

#define FD_SLOTS 54u

/*  What a request answers, and what &D0 &80 reports for the job behind it.
 *  Never 255: the LSAI ROM's getter uses that as its sentinel. */
enum {
    FD_OK        = 0,   /* done -- or accepted, for a request             */
    FD_BUSY      = 1,   /* a job is running                               */
    FD_EMPTY     = 2,   /* nothing in that slot                           */
    FD_BADSLOT   = 3,   /* not 1..54, or inside a bigger disc's slots     */
    FD_NODISC    = 4,   /* the drive is empty                             */
    FD_NOHOME    = 5,   /* |FLASHDISC, but the disc never came from a slot */
    FD_DAMAGED   = 6,   /* the slot's sum does not match its bytes        */
    FD_NOROOM    = 7,   /* too big, or it would run over another disc     */
    FD_NOLIB     = 8,   /* the library is not available on this build     */
    FD_TOOBIG    = 9,   /* bigger than the drive can mount                */
    FD_WRITEBACK = 10,  /* load accepted -- but the old disc goes back first */
};

void    flashdisc_init(void);           /* after fdc_init(): GO, and the disc */
void    flashdisc_tick(void);           /* every main-loop pass              */

uint8_t flashdisc_load(unsigned slot);
uint8_t flashdisc_save(unsigned slot);  /* 0 = the slot the disc came from   */
uint8_t flashdisc_erase(unsigned slot);
uint8_t flashdisc_status(void);         /* FD_OK idle, FD_BUSY, or the error */

/*  The console's upload: a .dsk straight into a slot, without touching the
 *  drive. Get the buffer, fill it, then store. */
uint8_t *flashdisc_stage(uint32_t *cap);
uint8_t flashdisc_store(unsigned slot, uint32_t len, const char *label);

/*  GO, remembered: on by default, saved when the console changes it. */
void    flashdisc_set_go(int on);
/*  The port pair, remembered the same way: 0 Amstrad &FB7E (the default),
 *  1 Vortex &FBF6. See fdc_set_vortex(). */
void    flashdisc_set_vortex(int on);
void    flashdisc_set_romfast(int on);  /* remember QS for the next boot */

/*  Slot n: 0 free, k = a disc using k slots, 254 = inside the disc before it. */
uint8_t flashdisc_slot_info(unsigned slot);
const char *flashdisc_label(unsigned slot);   /* "" if none */
uint32_t flashdisc_slot_len(unsigned slot);
unsigned flashdisc_drive_slot(void);           /* 0 = not from a slot */
int      flashdisc_drive_changed(void);        /* written since it was loaded */

void    flashdisc_list(void);           /* the console's listing, for the GUI */

/*  A disc back to the PC over the console, as hex: slot n, or 0 for the
 *  drive's working copy. Starts it; flashdisc_tick() sends it. */
uint8_t flashdisc_download(unsigned n);
int     flashdisc_downloading(void);

#endif
