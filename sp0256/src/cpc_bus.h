/* CPC expansion-bus interface. LambdaSpeak 4, GPL-3. */
#ifndef CPC_BUS_H
#define CPC_BUS_H
#include <stdbool.h>
#include <stdint.h>

/* Pin assignment -- must stay consecutive; see cpc_bus.pio. */
#define CPC_D0_PIN    0     /* .. GP7  */
#define CPC_A0_PIN    8     /* .. GP23 */
#define CPC_IORQ_PIN  24
#define CPC_RD_PIN    25
#define CPC_WR_PIN    26
#define CPC_DIR_PIN   27

void cpc_bus_init(void);
void cpc_bus_poll(void);              /* drain writes, refresh the status byte */
void cpc_bus_act_tick(void);          /* clears the GP45 activity LED */
uint32_t cpc_bus_idle_ms(void);       /* since the CPC last touched us */
void cpc_bus_debug(void);             /* what the PIO can actually see */
uint32_t cpc_bus_writes(void);        /* counter, for the console */
void cpc_bus_ald_test(void);          /* replay the SSA-1 handshake here */
void cpc_bus_trace_clear(void);       /* re-arm the speech-port trace   */
#endif
