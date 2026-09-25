/* UART passthrough, LambdaSpeak 3's serial mode (&F1).
   LambdaSpeak 4, GPL-3.

   This is also how the MP3 player works: there is no MP3 command group,
   because the Catalex module is a UART device and the CPC talks to it
   through this mode. Anything else on the header -- FTDI, an RS232 level
   converter, MIDI -- works the same way. */
#ifndef LS4_SERIAL_H
#define LS4_SERIAL_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

void ls4_serial_open(uint32_t baud, uint8_t bits, char parity, uint8_t stop);
void ls4_serial_close(void);
void ls4_serial_write(uint8_t b);
int  ls4_serial_read(uint8_t *b);     /* 0 when nothing is waiting */

#ifdef __cplusplus
}
#endif
#endif
