/* The hang recorder -- see hangrec.c. LambdaSpeak 4, GPL-3. */
#ifndef HANGREC_H
#define HANGREC_H
#include <stdint.h>

void hangrec_init(void);                 /* early in main(), on core 0 */
void hangrec_report(void);               /* console 'x' */
void hangrec_test(int kind);             /* 'x!' or 'x@': hang on purpose */
extern volatile uint32_t hangrec_main_hb;   /* ++ once per main-loop pass */

#endif
