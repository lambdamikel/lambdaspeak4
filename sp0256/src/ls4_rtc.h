/* Real-time clock, as LambdaSpeak 3 exposes it at &DD-&D1.
   LambdaSpeak 4, GPL-3.

   LambdaSpeak 3 uses a DS3231 on I2C, which also carries a temperature
   sensor -- that is why there is a "speak the temperature" command on a
   speech synthesiser. The backend is a weak hook so the protocol can be
   exercised without one. */
#ifndef LS4_RTC_H
#define LS4_RTC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t sec, min, hour;     /* 0-59, 0-59, 0-23              */
    uint8_t weekday;            /* 1 = Monday .. 7 = Sunday      */
    uint8_t date, month, year;  /* 1-31, 1-12, 00-99 meaning 20xx*/
    int16_t temp_c;             /* whole degrees Celsius         */
} ls4_time_t;

/* Returns 0 when no clock is fitted, which is not an error: LambdaSpeak 3
   ships without one and the commands simply report nothing. */
int  ls4_rtc_get(ls4_time_t *t);
void ls4_rtc_set_time(uint8_t hour, uint8_t min, uint8_t sec);
void ls4_rtc_set_date(uint8_t weekday, uint8_t date, uint8_t month, uint8_t year);
/*  The firmware's clock is read in the background, a bus step a main-loop
    pass; this is the step. No-op on the host. */
void ls4_rtc_tick(uint32_t now_ms);
/*  The last reading as LambdaSpeak 3's clock getters answer it, indexed by
    the getter byte less &D2 (&D2 temperature, &D3 hour, &D4 minute, &D5
    second, &D6 year, &D7 month, &D8 date, &D9 weekday), binary. For the bus
    interrupt, which answers a fast getter before the main loop can. */
extern volatile uint8_t ls4_rtc_fast[8];
extern volatile uint8_t ls4_rtc_fast_ok;

/* Renders the time, the date or the temperature as a sentence for DECtalk.
   Returns 0 if there is no clock to read. */
int  ls4_rtc_say_time(char *out, unsigned cap);
int  ls4_rtc_say_date(char *out, unsigned cap);
int  ls4_rtc_say_temp(char *out, unsigned cap);

#ifdef __cplusplus
}
#endif
#endif
