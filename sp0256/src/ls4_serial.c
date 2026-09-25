/* UART passthrough. LambdaSpeak 4, GPL-3. */
#include "ls4_serial.h"

/* Default backend: no UART. The firmware overrides these with a PIO or
   hardware UART on the serial header. */
__attribute__((weak)) void ls4_serial_open(uint32_t baud, uint8_t bits,
                                           char parity, uint8_t stop)
{ (void)baud; (void)bits; (void)parity; (void)stop; }
__attribute__((weak)) void ls4_serial_close(void) { }
__attribute__((weak)) void ls4_serial_write(uint8_t b) { (void)b; }
__attribute__((weak)) int  ls4_serial_read(uint8_t *b) { (void)b; return 0; }
