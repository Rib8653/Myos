/* RibOS 1.0 - CMOS real-time clock. */
#include "pc.h"

static uint8_t cmos(uint8_t reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

static int bcd(int v) { return (v & 0x0F) + (v >> 4) * 10; }

static void read_raw(rtc_time_t *t)
{
    while (cmos(0x0A) & 0x80)    /* update in progress */
        ;
    t->sec = cmos(0x00);
    t->min = cmos(0x02);
    t->hour = cmos(0x04);
    t->day = cmos(0x07);
    t->month = cmos(0x08);
    t->year = cmos(0x09);
}

void rtc_read(rtc_time_t *t)
{
    rtc_time_t a, b;
    read_raw(&a);
    do {
        b = a;
        read_raw(&a);
    } while (a.sec != b.sec || a.min != b.min || a.hour != b.hour || a.day != b.day);

    uint8_t status_b = cmos(0x0B);
    bool pm = a.hour & 0x80;
    a.hour &= 0x7F;
    if (!(status_b & 0x04)) {
        a.sec = bcd(a.sec);
        a.min = bcd(a.min);
        a.hour = bcd(a.hour);
        a.day = bcd(a.day);
        a.month = bcd(a.month);
        a.year = bcd(a.year);
    }
    if (!(status_b & 0x02)) {        /* 12 hour mode */
        a.hour %= 12;
        if (pm)
            a.hour += 12;
    }
    a.year += 2000;
    /* Sakamoto's day-of-week algorithm */
    static const int offs[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int y = a.year - (a.month < 3);
    a.weekday = (y + y / 4 - y / 100 + y / 400 + offs[(a.month - 1) % 12] + a.day) % 7;
    *t = a;
}
