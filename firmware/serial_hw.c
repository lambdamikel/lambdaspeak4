/* The UART behind serial mode -- and therefore behind both the MP3 module
 * and MIDI.  LambdaSpeak 4, GPL-3.
 *
 * One port, as on LambdaSpeak 3: the MP3 module and an FTDI cable share it
 * there, and the MIDI header shares it here. Which one is fitted is a board
 * decision, not a firmware one, because the protocol only ever exposes a
 * single serial mode. There is GPIO to spare for a second UART if the
 * protocol ever grows a way to choose between them.
 *
 * MIDI needs an optocoupler on the receive side (a 6N138 or H11L1) and two
 * resistors on the transmit side. That is the whole interface -- no breakout
 * board -- and it is why baud index 6 exists.
 */
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "ls4_serial.h"

#define SER_UART   uart1
#define SER_TX_PIN 30
#define SER_RX_PIN 31

static int ser_open = 0;

void ls4_serial_open(uint32_t baud, uint8_t bits, char parity, uint8_t stop)
{
    if (ser_open) uart_deinit(SER_UART);

    uart_init(SER_UART, baud);
    gpio_set_function(SER_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(SER_RX_PIN, GPIO_FUNC_UART);
    uart_set_format(SER_UART, bits, stop,
                    parity == 'O' ? UART_PARITY_ODD :
                    parity == 'E' ? UART_PARITY_EVEN : UART_PARITY_NONE);
    uart_set_fifo_enabled(SER_UART, true);
    ser_open = 1;
}

void ls4_serial_close(void)
{
    if (!ser_open) return;
    uart_deinit(SER_UART);
    ser_open = 0;
}

void ls4_serial_write(uint8_t b)
{
    if (ser_open) uart_putc_raw(SER_UART, (char)b);
}

int ls4_serial_read(uint8_t *b)
{
    if (!ser_open || !uart_is_readable(SER_UART)) return 0;
    *b = (uint8_t)uart_getc(SER_UART);
    return 1;
}
