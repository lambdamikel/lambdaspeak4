/*  opl3.h -- an OPL3 (YMF262) in software: 18 FM channels, 36 operators, 8
 *  waveforms, four-operator voices and the drums. An OPL2 (AdLib) program
 *  uses the first 9 channels and finds an OPL2.
 *
 *  Copyright (c) 2026, WacKEDmaN. Copyright (c) 2021, Aaron Giles (ymfm).
 *  BSD 3-Clause: see opl3.c for the licence and what was changed. */
#ifndef OPL3_H
#define OPL3_H
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

/*  The card's real output rate: 150 MHz / 252 clocks / 27 periods a sample. */
#define OPL3_OUT_HZ 22045.855f
#define OPL3_BLOCK  8           /* made at a time, at twice that */
#define OPL3_OUT    (OPL3_BLOCK / 2)

void opl3_init(void);
void opl3_reset(void);
void opl3_write(unsigned reg, uint8_t v);       /* 0-&1FF, bank 1 from &100 */
void opl3_block(int32_t out[OPL3_OUT]);         /* the next samples: +-8191 a full channel */
bool opl3_active(void);                         /* is anything still sounding? */

#ifdef __cplusplus
}
#endif
#endif
