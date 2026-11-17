/* The DS3231 on J5, for LambdaSpeak AI.  GPL-3.
 *
 * ls4_rtc.c declares its backend as weak hooks and says the firmware
 * overrides them with the DS3231. Until now nothing did, so every clock
 * command answered "no clock fitted" on a board that had a working clock
 * sitting on it, battery and all.
 *
 * IT HAS TO BE BIT-BANGED, and that is the board rather than a preference.
 * J5 is wired SDA to GP33 and SCL to GP34, and the RP2350 offers I2C there
 * as GP32/GP33 = I2C0 SDA/SCL and GP34/GP35 = I2C1 SDA/SCL -- so the two
 * roles are exactly inverted from what the card needs, and the pins belong
 * to different instances regardless. Neither block can drive this pair, and
 * the two pairs that would work are taken: GP32 is AUDIO and GP35 is LED0.
 * Reaching for hardware_i2c here fails silently: the pins never move.
 *
 * None of which costs anything. A DS3231 is a 100 kHz part, and the ZS-042
 * module carries its own pull-ups to VCC -- which is why J5 pin 3 is +3.3 V
 * and not +5 V, the module pulling the bus up to whatever it is given.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "ls4_rtc.h"

#define SDA_PIN 33
#define SCL_PIN 34
#define I2C_T   5                      /* us per half bit, about 100 kHz */
#define DS3231  0x68

static void sda_lo(void) { gpio_set_dir(SDA_PIN, GPIO_OUT); }
static void sda_hi(void) { gpio_set_dir(SDA_PIN, GPIO_IN);  }
static void scl_lo(void) { gpio_set_dir(SCL_PIN, GPIO_OUT); }

/* Releases SCL and waits for it to rise, which is how a slave stretches the
   clock. The timeout is what stops an absent module hanging the firmware --
   this runs from the same loop that services the CPC bus. */
static bool scl_hi(void)
{
    gpio_set_dir(SCL_PIN, GPIO_IN);
    for (int i = 0; i < 1000; ++i) {
        if (gpio_get(SCL_PIN)) return true;
        busy_wait_us(1);
    }
    return false;
}

static bool inited;

static void bus_init(void)
{
    if (inited) return;
    /* The output register stays 0 for both pins for ever: open-drain here is
       direction, not level. Driving a hard high would fight the pull-ups. */
    gpio_init(SDA_PIN); gpio_put(SDA_PIN, 0); gpio_set_dir(SDA_PIN, GPIO_IN);
    gpio_init(SCL_PIN); gpio_put(SCL_PIN, 0); gpio_set_dir(SCL_PIN, GPIO_IN);
    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);
    inited = true;
}

static void i2c_start(void)
{
    sda_hi(); scl_hi(); busy_wait_us(I2C_T);
    sda_lo(); busy_wait_us(I2C_T);
    scl_lo(); busy_wait_us(I2C_T);
}

static void i2c_stop(void)
{
    sda_lo(); busy_wait_us(I2C_T);
    scl_hi(); busy_wait_us(I2C_T);
    sda_hi(); busy_wait_us(I2C_T);
}

static bool i2c_tx(uint8_t v)
{
    for (int i = 0; i < 8; ++i) {
        if (v & 0x80u) sda_hi(); else sda_lo();
        v = (uint8_t)(v << 1);
        busy_wait_us(I2C_T);
        if (!scl_hi()) return false;
        busy_wait_us(I2C_T);
        scl_lo(); busy_wait_us(I2C_T);
    }
    sda_hi(); busy_wait_us(I2C_T);
    if (!scl_hi()) return false;
    busy_wait_us(I2C_T);
    const bool ack = !gpio_get(SDA_PIN);
    scl_lo(); busy_wait_us(I2C_T);
    return ack;
}

static uint8_t i2c_rx(bool ack)
{
    uint8_t v = 0;
    sda_hi();
    for (int i = 0; i < 8; ++i) {
        busy_wait_us(I2C_T);
        if (!scl_hi()) return 0xff;
        busy_wait_us(I2C_T);
        v = (uint8_t)((v << 1) | (gpio_get(SDA_PIN) ? 1u : 0u));
        scl_lo(); busy_wait_us(I2C_T);
    }
    if (ack) sda_lo(); else sda_hi();
    busy_wait_us(I2C_T);
    scl_hi(); busy_wait_us(I2C_T);
    scl_lo(); sda_hi(); busy_wait_us(I2C_T);
    return v;
}

static bool regs_read(uint8_t at, uint8_t *r, unsigned n)
{
    bus_init();
    i2c_start();
    if (!i2c_tx(DS3231 << 1) || !i2c_tx(at)) { i2c_stop(); return false; }
    i2c_start();
    if (!i2c_tx((DS3231 << 1) | 1u))         { i2c_stop(); return false; }
    for (unsigned i = 0; i < n; ++i) r[i] = i2c_rx(i + 1 < n);
    i2c_stop();
    return true;
}

static bool regs_write(uint8_t at, const uint8_t *r, unsigned n)
{
    bus_init();
    i2c_start();
    bool ok = i2c_tx(DS3231 << 1) && i2c_tx(at);
    for (unsigned i = 0; ok && i < n; ++i) ok = i2c_tx(r[i]);
    i2c_stop();
    return ok;
}

static unsigned bcd(uint8_t v)      { return (v >> 4) * 10u + (v & 0x0fu); }
static uint8_t  to_bcd(unsigned v)  { return (uint8_t)(((v / 10u) << 4) | (v % 10u)); }

/*  ---- read in the background, answered from a copy -------------------
 *
 *  A clock read is three transactions, 25 bytes on a 100 kHz bus bit-banged
 *  with busy-waits: about 3 ms during which this function owned the main
 *  loop -- the loop that keeps the CPC's read responders stocked. So every
 *  getter for the clock starved the reads that followed it: &EE, 238, in
 *  |BIGCLOCK's digits now and then, and all of FutureOS's clock, which polls
 *  every 16 us and gives up long before 3 ms (22,103 starved reads in one
 *  session, 2026-11-17).
 *
 *  Now the same transactions run as a list of bus steps, one step per main
 *  loop pass and never less than I2C_T apart, from ls4_rtc_tick(); a whole
 *  read takes about 6 ms of passes and costs each pass one GPIO write. The
 *  result goes into `cache`, refreshed every RTC_EVERY_MS, and a getter is
 *  answered from it at once. Only the first read after boot, and the rare
 *  writes (setting the clock, clearing OSF), still use the blocking path. */
#define RTC_EVERY_MS 100u

typedef enum { OP_START, OP_TX, OP_RX_ACK, OP_RX_NACK, OP_STOP } op_t;
typedef struct { uint8_t op, val; } rop_t;

static rop_t    job[32];
static unsigned job_n, job_pc, job_ph, job_bit, job_rxn;
static uint8_t  job_sh, job_rx[16];
static bool     job_on, job_fail;
static uint32_t job_t, job_stretch, job_last_ms;

static ls4_time_t cache;
static bool       cache_ok, cache_tried;

static void publish(void)
{
    if (!cache_ok) { ls4_rtc_fast_ok = 0; return; }
    ls4_rtc_fast[0] = (uint8_t)(cache.temp_c < 0 ? 0 : cache.temp_c);
    ls4_rtc_fast[1] = cache.hour;
    ls4_rtc_fast[2] = cache.min;
    ls4_rtc_fast[3] = cache.sec;
    ls4_rtc_fast[4] = cache.year;
    ls4_rtc_fast[5] = cache.month;
    ls4_rtc_fast[6] = cache.date;
    ls4_rtc_fast[7] = cache.weekday;
    ls4_rtc_fast_ok = 1;
}

static void job_add(uint8_t op, uint8_t val)
{
    if (job_n < sizeof job / sizeof job[0]) { job[job_n].op = op; job[job_n].val = val; job_n++; }
}

static void job_read(uint8_t at, unsigned n)
{
    job_add(OP_START, 0);
    job_add(OP_TX, DS3231 << 1);
    job_add(OP_TX, at);
    job_add(OP_START, 0);
    job_add(OP_TX, (DS3231 << 1) | 1u);
    for (unsigned i = 0; i < n; ++i) job_add(i + 1 < n ? OP_RX_ACK : OP_RX_NACK, 0);
    job_add(OP_STOP, 0);
}

/*  One bus step. Returns false while waiting on a clock stretch. Mirrors
 *  i2c_start/i2c_tx/i2c_rx/i2c_stop above, step for step. */
static bool job_step(void)
{
    const rop_t o = job[job_pc];
    switch (o.op) {
    case OP_START:                      /* sda_hi scl_hi | sda_lo | scl_lo */
        if (job_ph == 0) { sda_hi(); gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 1; return true; }
        if (job_ph == 1) { if (!gpio_get(SCL_PIN)) return false; sda_lo(); job_ph = 2; return true; }
        scl_lo(); break;
    case OP_STOP:                       /* sda_lo | scl_hi | sda_hi */
        if (job_ph == 0) { sda_lo(); job_ph = 1; return true; }
        if (job_ph == 1) { gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 2; return true; }
        if (job_ph == 2) { if (!gpio_get(SCL_PIN)) return false; sda_hi(); break; }
        break;
    case OP_TX:
        if (job_bit < 8u) {             /* data bit: sda | scl_hi | scl_lo */
            if (job_ph == 0) {
                if ((o.val << job_bit) & 0x80u) sda_hi(); else sda_lo();
                job_ph = 1; return true;
            }
            if (job_ph == 1) { gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 2; return true; }
            if (job_ph == 2) { if (!gpio_get(SCL_PIN)) return false; job_ph = 3; return true; }
            scl_lo(); job_ph = 0; job_bit++; return true;
        }
        /* the slave's ACK: sda_hi | scl_hi | sample, scl_lo */
        if (job_ph == 0) { sda_hi(); job_ph = 1; return true; }
        if (job_ph == 1) { gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 2; return true; }
        if (job_ph == 2) { if (!gpio_get(SCL_PIN)) return false; job_ph = 3; return true; }
        if (gpio_get(SDA_PIN)) job_fail = true;     /* NACK: nobody there */
        scl_lo();
        break;
    case OP_RX_ACK: case OP_RX_NACK:
        if (job_bit < 8u) {             /* sda released | scl_hi | sample, scl_lo */
            if (job_ph == 0) { sda_hi(); job_ph = 1; return true; }
            if (job_ph == 1) { gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 2; return true; }
            if (job_ph == 2) { if (!gpio_get(SCL_PIN)) return false; job_ph = 3; return true; }
            job_sh = (uint8_t)((job_sh << 1) | (gpio_get(SDA_PIN) ? 1u : 0u));
            scl_lo(); job_ph = 0; job_bit++; return true;
        }
        /* our ACK or NACK: sda | scl_hi | scl_lo, sda_hi */
        if (job_ph == 0) { if (o.op == OP_RX_ACK) sda_lo(); else sda_hi(); job_ph = 1; return true; }
        if (job_ph == 1) { gpio_set_dir(SCL_PIN, GPIO_IN); job_ph = 2; return true; }
        if (job_ph == 2) { if (!gpio_get(SCL_PIN)) return false; job_ph = 3; return true; }
        scl_lo(); sda_hi();
        if (job_rxn < sizeof job_rx) job_rx[job_rxn++] = job_sh;
        job_sh = 0;
        break;
    }
    job_pc++; job_ph = 0; job_bit = 0;
    return true;
}

static bool decode(const uint8_t *r, const uint8_t *tr, bool tr_ok,
                   uint8_t st, bool st_ok, ls4_time_t *t);

void ls4_rtc_tick(uint32_t now_ms)
{
    if (!inited || !cache_tried) return;   /* the first read is the blocking one */
    if (!job_on) {
        if ((uint32_t)(now_ms - job_last_ms) < RTC_EVERY_MS) return;
        job_last_ms = now_ms;
        job_n = job_pc = job_ph = job_bit = job_rxn = 0; job_sh = 0;
        job_fail = false;
        job_read(0x00, 7);
        job_read(0x0F, 1);
        job_read(0x11, 2);
        job_on = true;
        job_t = time_us_32();
        job_stretch = 0;
    }
    /*  At most one step a pass, and never two within I2C_T: the blocking
     *  path's busy-waits were the bus timing, and the loop is sometimes
     *  quicker than they were. */
    const uint32_t us = time_us_32();
    if ((uint32_t)(us - job_t) < I2C_T) return;
    job_t = us;
    if (!job_step()) {
        /* A stretched clock. The blocking path gave up after about 1 ms. */
        if (++job_stretch > 200u) job_fail = true; else return;
    } else job_stretch = 0;
    if (job_fail || job_pc >= job_n) {
        if (job_fail) {
            sda_hi(); gpio_set_dir(SCL_PIN, GPIO_IN);   /* let the bus go */
            cache_ok = false;
            publish();
            job_on = false;
            return;
        } else {
            ls4_time_t t;
            const bool ok = decode(job_rx, job_rx + 8, true, job_rx[7], true, &t);
            if (ok) cache = t;
            cache_ok = ok;
        }
        publish();
        job_on = false;
    }
}

/*  A blocking transaction may not overlap the background one: they share
 *  the two pins. Finish the bus cleanly and drop the job; the next tick
 *  starts a fresh one. */
static void job_cancel(void)
{
    if (!job_on) return;
    job_on = false;
    bus_init();
    i2c_stop();
}

int ls4_rtc_get(ls4_time_t *t)
{
    if (cache_tried) {
        if (!cache_ok) return 0;
        *t = cache;
        return 1;
    }
    /* The first read after boot: blocking, to have a copy at all. */
    job_cancel();
    cache_tried = true;
    uint8_t r[7], tr[2], st = 0;
    if (!regs_read(0x00, r, sizeof r)) { cache_ok = false; publish(); return 0; }
    const bool st_ok = regs_read(0x0F, &st, 1);
    const bool tr_ok = regs_read(0x11, tr, 2);
    cache_ok = decode(r, tr, tr_ok, st, st_ok, &cache);
    publish();
    if (!cache_ok) return 0;
    *t = cache;
    return 1;
}

static bool decode(const uint8_t *r, const uint8_t *tr, bool tr_ok,
                   uint8_t st, bool st_ok, ls4_time_t *t)
{

    if (st_ok && (st & 0x80u)) {
        /* OSF latches the first time the oscillator ever halts and stays set
           until something clears it -- right through a module that has since
           been set and is keeping perfect time. So it cannot mean "no clock"
           on its own, and the first cut of this reported a working,
           battery-backed DS3231 as absent for exactly that reason.

           With the year it does mean something: OSF set AND a year of 00 is
           a part that has never been set, and announcing 2000-01-01 as if it
           were real is worse than saying nothing. Otherwise the time is
           good, so clear the flag and carry on. */
        if (bcd(r[6]) == 0u) return false;
        st = (uint8_t)(st & ~0x80u);
        job_cancel();                   /* rare: once after a stop */
        (void)regs_write(0x0F, &st, 1);
    }

    /* Bit 6 of the hours register selects 12-hour mode. The part powers up
       in 24-hour and nothing here ever sets it, but read it rather than
       assume: a module out of someone else's project might differ. */
    t->sec     = (uint8_t)bcd(r[0] & 0x7Fu);
    t->min     = (uint8_t)bcd(r[1] & 0x7Fu);
    t->hour    = (uint8_t)((r[2] & 0x40u)
                   ? bcd(r[2] & 0x1Fu) % 12u + ((r[2] & 0x20u) ? 12u : 0u)
                   : bcd(r[2] & 0x3Fu));
    t->weekday = (uint8_t)(r[3] & 0x07u);
    t->date    = (uint8_t)bcd(r[4] & 0x3Fu);
    t->month   = (uint8_t)bcd(r[5] & 0x1Fu);
    t->year    = (uint8_t)bcd(r[6]);

    /* 0x11 is whole degrees, signed; 0x12's top two bits are quarters. The
       interface wants whole degrees, so the fraction only decides rounding. */
    t->temp_c = 0;
    if (tr_ok) {
        int16_t whole = (int16_t)(int8_t)tr[0];
        t->temp_c = (int16_t)(whole + (((tr[1] >> 6) >= 2) ? 1 : 0));
    }
    return true;
}

void ls4_rtc_set_time(uint8_t hour, uint8_t min, uint8_t sec)
{
    /* Writing the seconds register clears the oscillator-stop flag's cause,
       but not the flag: clear it explicitly, or a clock that has been set
       still reports itself as never having run. */
    const uint8_t r[3] = { to_bcd(sec % 60u), to_bcd(min % 60u),
                           to_bcd(hour % 24u) };
    uint8_t st;
    job_cancel();
    (void)regs_write(0x00, r, sizeof r);
    if (regs_read(0x0F, &st, 1)) {
        st = (uint8_t)(st & ~0x80u);
        (void)regs_write(0x0F, &st, 1);
    }
    cache_tried = false;                /* the next getter reads afresh */
}

void ls4_rtc_set_date(uint8_t weekday, uint8_t date, uint8_t month, uint8_t year)
{
    const uint8_t r[4] = { (uint8_t)(weekday ? weekday & 7u : 1u),
                           to_bcd(date  ? date  : 1u),
                           to_bcd(month ? month : 1u),
                           to_bcd(year % 100u) };
    job_cancel();
    (void)regs_write(0x03, r, sizeof r);
    cache_tried = false;                /* the next getter reads afresh */
}
