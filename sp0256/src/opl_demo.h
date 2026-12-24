/*  opl_demo.h -- a short tune for the OPL3, for the console and the host.  GPL-3. */
#ifndef OPL_DEMO_H
#define OPL_DEMO_H
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
void opl_demo_start(uint32_t now_us);
void opl_demo_stop(uint32_t now_us);
bool opl_demo_tick(uint32_t now_us);    /* false once it is over */
void opl_demo_load(uint32_t now_us);    /* all 18 channels at once, held: the worst case */
#ifdef __cplusplus
}
#endif
#endif
