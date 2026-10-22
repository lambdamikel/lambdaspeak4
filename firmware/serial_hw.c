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
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "hardware/gpio.h"
#include "ls4_serial.h"

/*  uart0, not uart1, and funcsel 11 rather than the obvious one.
 *
 *  On RP2350 GP30/GP31 carry **UART0** on `GPIO_FUNC_UART_AUX` (funcsel 11).
 *  Funcsel 2 -- what `GPIO_FUNC_UART` asks for -- is `UART0 CTS`/`RTS` on
 *  these pins, which sends nothing and reports no error anywhere.
 *  `docs/board.md` records the trap and `firmware/smoke/` has always done it
 *  right, which is how the MP3 module and MIDI were proved on the bench.
 *
 *  This file had `uart1` and `GPIO_FUNC_UART`, so the serial path in the
 *  *real* firmware could never have emitted a byte -- wrong instance and
 *  wrong function, each enough on its own. Everything serial-shaped that
 *  has ever been seen working on this card was the smoke build. Same family
 *  of trap as the I2C pins: high GPIOs whose function map is not the one
 *  GP0-GP29 teaches. */
#define SER_UART   uart0
#define SER_TX_PIN 30
#define SER_RX_PIN 31

static int ser_open = 0;

/*  Transmit ring.
 *
 *  `uart_putc_raw` blocks until the hardware FIFO has room, and that is the
 *  wrong thing to do here: this is called from the main loop, by way of a CPC
 *  write, and the write watcher's RX FIFO is four deep with `push noblock`.
 *  Stall the loop for 320 us -- one MIDI byte on the wire -- and the CPC's
 *  next writes are discarded silently. That is the documented TRACKER
 *  failure, where program changes went missing and a channel stayed on
 *  Acoustic Grand Piano.
 *
 *  So a write enqueues and returns, and the loop drains.
 *
 *  **Overflow is not what this is for, and song playback does not even come
 *  close.** Measured in MAME, `MPLAY.BIN` streaming ALF.BIN emits its
 *  121-byte opening burst -- a GS reset and sixteen channels of setup, all
 *  at zero time delta -- at 661 us per byte, and its busiest single frame at
 *  500 us. Both are slower than the 320 us a byte takes on the wire, so the
 *  CPC cannot saturate the cable even flat out; the hardware FIFO alone
 *  would do. Only the bytes that must sound together are bursted, which is
 *  why the zero-delta runs are chords and drum hits, and a whole song is
 *  7958 bytes over 67 seconds -- about 4% of the cable.
 *
 *  **TRACKER is what needs the queue.** Its first CPC version sent MIDI
 *  bytes 98 us apart, three times the wire rate, and 88% of them were too
 *  fast; the ones lost were program changes, so a channel stayed on
 *  Acoustic Grand Piano. See `docs/serial-and-midi.md`. A writer at that
 *  rate fills a 32-byte FIFO in 3 ms and then every `uart_putc_raw` blocks
 *  for up to 320 us -- in the main loop, which is what services the bus.
 *  512 bytes absorbs 50 ms of that.
 *
 *  So: never block here, whatever the queue depth. The card's only duty is
 *  not to drop anything. */
#define SER_TX_RING 512
static uint8_t  tx_ring[SER_TX_RING];
static volatile unsigned tx_w, tx_r;
static volatile uint32_t tx_drops;

void ls4_serial_open(uint32_t baud, uint8_t bits, char parity, uint8_t stop)
{
    if (ser_open) uart_deinit(SER_UART);

    /* A rate change abandons whatever was queued at the old one. */
    tx_w = tx_r = 0;

    uart_init(SER_UART, baud);
    gpio_set_function(SER_TX_PIN, GPIO_FUNC_UART_AUX);
    gpio_set_function(SER_RX_PIN, GPIO_FUNC_UART_AUX);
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
    if (!ser_open) return;

    /* Straight to the hardware while the ring is empty, so a lone byte --
       an MP3 command, a mode announcement -- costs nothing extra and
       nothing can be reordered behind it. */
    if (tx_w == tx_r && uart_is_writable(SER_UART)) {
        uart_get_hw(SER_UART)->dr = b;
        return;
    }
    const unsigned n = (tx_w + 1u) % SER_TX_RING;
    if (n == tx_r) { tx_drops++; return; }   /* 512 bytes behind: give up */
    tx_ring[tx_w] = b;
    tx_w = n;
}

void ls4_serial_poll(void)
{
    while (tx_w != tx_r && uart_is_writable(SER_UART)) {
        uart_get_hw(SER_UART)->dr = tx_ring[tx_r];
        tx_r = (tx_r + 1u) % SER_TX_RING;
    }
}

unsigned ls4_serial_tx_queued(void)
{
    return (tx_w - tx_r) % SER_TX_RING;
}

uint32_t ls4_serial_tx_drops(void) { return tx_drops; }

/*  Is the serial path actually wired up?
 *
 *  Worth having in the real firmware and not only in `smoke/`, because the
 *  bug this exists to catch was precisely the difference between the two.
 *  `gpio_get_function` reporting 11 is the whole proof, and it needs nothing
 *  plugged in -- which makes it the first thing to check before blaming a
 *  module, a cable or the CPC. */
void ls4_serial_report(void)
{
    printf("serial: %s, uart0 on GP30/GP31\n",
           ser_open ? "open" : "closed (no mode has asked for it yet)");
    /*  31 is GPIO_FUNC_NULL -- the pins have not been assigned to anything
        yet, which is the normal state until a mode opens the UART. Saying
        "want 11" next to a 31 reads like a failure and is not one, so the
        closed case says what to do instead. */
    const int fx = gpio_get_function(SER_TX_PIN);
    const int fr = gpio_get_function(SER_RX_PIN);
    printf("  GP30 funcsel %d, GP31 funcsel %d  -- %s\n", fx, fr,
           !ser_open      ? "unassigned until the UART is opened; press 'S',"
                            " or select &F1 or &EA from the CPC, then 's' again"
           : (fx == 11 && fr == 11)
                          ? "11 is UART_AUX: correct"
                          : "WRONG -- 11 is UART_AUX; 2 is CTS/RTS here and"
                            " sends nothing at all");
    printf("  tx queued %u, dropped %u\n",
           ls4_serial_tx_queued(), (unsigned)tx_drops);
    if (!ser_open) return;
    printf("  rx waiting: %s\n", uart_is_readable(SER_UART) ? "yes" : "no");

    /*  Receive errors, which is the number that matters for MIDI IN.
     *
     *  The FIFO is 32 bytes and 31250 baud fills it in 10 ms, so any stall
     *  past that loses bytes -- and losing one MIDI status byte makes the
     *  parser ignore every note until the next one arrives. That looks from
     *  the outside like "sometimes it does not trigger the drum", which is
     *  easy to put down to the CPC being slow; the trigger never involves
     *  the CPC at all. OE is the one to watch. RSR is write-to-clear. */
    const uint32_t rsr = uart_get_hw(SER_UART)->rsr & 0xFu;
    printf("  rx errors: overrun %u  break %u  parity %u  framing %u%s\n",
           (rsr >> 3) & 1u, (rsr >> 2) & 1u, (rsr >> 1) & 1u, rsr & 1u,
           rsr ? "   <-- bytes were lost" : "");
    uart_get_hw(SER_UART)->rsr = 0xFu;
}

/*  Send one YX5300 frame, so the MP3 module can be made to answer without
 *  the CPC being involved at all. Same frame MP3.BAS builds. */
void ls4_serial_mp3_cmd(uint8_t cmd, uint8_t hi, uint8_t lo)
{
    const uint8_t f[] = { 0x7E, 0xFF, 0x06, cmd, 0x00, hi, lo, 0xEF };
    if (!ser_open) ls4_serial_open(9600u, 8u, 'N', 1u);
    for (unsigned i = 0; i < sizeof f; i++) ls4_serial_write(f[i]);
    ls4_serial_poll();
    printf("mp3: sent %02x %02x %02x\n", cmd, hi, lo);
}

int ls4_serial_read(uint8_t *b)
{
    if (!ser_open || !uart_is_readable(SER_UART)) return 0;
    *b = (uint8_t)uart_getc(SER_UART);
    return 1;
}
