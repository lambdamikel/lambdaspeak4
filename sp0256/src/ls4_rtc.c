/* Real-time clock. LambdaSpeak 4, GPL-3. */
#include "ls4_rtc.h"
#include <stdio.h>

/* Default backend: a clock that is not fitted. The firmware overrides these
   with the DS3231 on I2C; the host harness overrides them with a fixed time
   so the spoken output is reproducible. */
__attribute__((weak)) int  ls4_rtc_get(ls4_time_t *t) { (void)t; return 0; }
__attribute__((weak)) void ls4_rtc_set_time(uint8_t h, uint8_t m, uint8_t s)
{ (void)h; (void)m; (void)s; }
__attribute__((weak)) void ls4_rtc_set_date(uint8_t w, uint8_t d, uint8_t mo, uint8_t y)
{ (void)w; (void)d; (void)mo; (void)y; }
__attribute__((weak)) void ls4_rtc_tick(uint32_t now_ms) { (void)now_ms; }
volatile uint8_t ls4_rtc_fast[8];
volatile uint8_t ls4_rtc_fast_ok;

static const char *const dayname[] = {
    "", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
    "Saturday", "Sunday"
};
static const char *const monthname[] = {
    "", "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

int ls4_rtc_say_time(char *out, unsigned cap)
{
    ls4_time_t t;
    if (!ls4_rtc_get(&t)) return 0;
    /* Spelled out rather than left as digits: DECtalk reads "9:05" as
       "nine colon zero five". */
    snprintf(out, cap, "It is %u %s%u %s.",
             t.hour % 12u ? t.hour % 12u : 12u,
             t.min < 10u ? "oh " : "", t.min,
             t.hour < 12u ? "in the morning" : "in the afternoon");
    return 1;
}

int ls4_rtc_say_date(char *out, unsigned cap)
{
    ls4_time_t t;
    if (!ls4_rtc_get(&t)) return 0;
    snprintf(out, cap, "It is %s, the %u of %s, 20%02u.",
             dayname[t.weekday > 7u ? 0u : t.weekday],
             t.date, monthname[t.month > 12u ? 0u : t.month], t.year);
    return 1;
}

int ls4_rtc_say_temp(char *out, unsigned cap)
{
    ls4_time_t t;
    if (!ls4_rtc_get(&t)) return 0;
    snprintf(out, cap, "It is %d degrees Celsius.", t.temp_c);
    return 1;
}
