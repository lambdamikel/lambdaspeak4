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
void ls4_serial_write(uint8_t b);     /* queues; never blocks the main loop */
int  ls4_serial_read(uint8_t *b);     /* 0 when nothing is waiting */

/*  Drains the transmit queue into the UART. Must be called from the main
    loop: a write only enqueues, because blocking there for the 320 us a MIDI
    byte takes on the wire is long enough for the write watcher's four-deep
    FIFO to discard the CPC's next writes. */
void     ls4_serial_poll(void);
unsigned ls4_serial_tx_queued(void);  /* how far behind the wire we are */
uint32_t ls4_serial_tx_drops(void);   /* bytes lost to a full queue */

/* Diagnostics, for the USB console. ls4_serial_report() prints the GPIO
   function select, which is the one thing that proves the serial path is
   wired to the right peripheral -- and it needs nothing plugged in. */
void ls4_serial_report(void);
void ls4_serial_mp3_cmd(uint8_t cmd, uint8_t hi, uint8_t lo);

#ifdef __cplusplus
}
#endif
#endif
