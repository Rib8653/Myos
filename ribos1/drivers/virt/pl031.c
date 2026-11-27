/* RibOS 1.0 - ARM PL031 real-time clock (seconds since 1970). */
#include "virt.h"

void rtc_read(rtc_time_t *t)
{
    uint32_t secs = plat.rtc ? mmio_read32(plat.rtc) : timer_ms() / 1000;
    rtc_from_unix(secs, t);
}
