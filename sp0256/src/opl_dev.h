/*  opl_dev.h -- the AdLib/OPL3 as the CPC sees it.  LambdaSpeak 4, GPL-3.
 *
 *      &FFC4 / &FFC5   FM registers 0-255: select, write     (an AdLib's)
 *      &FFC6 / &FFC7   FM registers 256-511: select, write   (an OPL3's)
 *
 *  Where SymbOS, the AMSDAP and the Ultraboost have them. Write only so far:
 *  the status port at &FFC4 is not answered, so a program that looks for the
 *  chip through its timers does not find it. That also makes it safe beside
 *  an Ultraboost, which does answer: both hear every write, one drives the bus.
 *
 *  &FFxx is Amdrum's too. In Amdrum mode the whole page is Amdrum's.
 *
 *  Three places run this. The bus interrupt on core 0 stamps each write with
 *  the time and queues it; core 1 -- DECtalk's, and idle whenever nothing is
 *  spoken -- makes the sound, applying each write at its own time; the mixer
 *  on core 0 takes it out of a ring. The sound runs 30 to 50 ms behind
 *  the CPC, and evenly, whatever the main loop and DECtalk are doing. */
#ifndef OPL_DEV_H
#define OPL_DEV_H
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

static inline int opl_is_port(uint16_t a) { return (a & 0xFFFCu) == 0xFFC4u; }

void    opl_dev_init(void);
void    opl_dev_enable(bool on);
void    opl_bus_write(uint16_t addr, uint8_t d, uint32_t now_us);  /* the ISR, or the console */
void    opl_bus_reset(uint32_t now_us);     /* every channel off, registers cleared */
void    opl_service(uint32_t now_us);       /* core 1: make what is due */
int16_t opl_mix(void);                      /* the mixer: the next sample */

typedef struct {
    bool     enabled, running;
    uint32_t writes, lost;          /* register writes taken; queue full */
    uint32_t blocks, skipped;       /* 181 us of sound made; left out because the ring was full */
    uint32_t dry;                   /* samples the mixer wanted while it ran and did not get */
    uint32_t busy_us, busy_max_us;  /* core 1's time in it, and the longest visit */
    uint32_t late_max_us;           /* the furthest it has been behind */
    int32_t  peak;
} opl_stats_t;
void    opl_dev_stats(opl_stats_t *s);      /* and starts the counts again */

#ifdef __cplusplus
}
#endif
#endif
