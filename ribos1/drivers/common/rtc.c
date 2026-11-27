/* RibOS 1.0 - calendar helpers shared by the clock drivers. */
#include "drivers.h"

const char *const rtc_day_names[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
const char *const rtc_month_names[12] = { "January", "February", "March", "April", "May", "June", "July",
                                          "August", "September", "October", "November", "December" };

/* seconds since 1970-01-01 to a calendar date (Howard Hinnant's algorithm) */
void rtc_from_unix(uint64_t secs, rtc_time_t *t)
{
    int64_t days = secs / 86400;
    uint32_t rem = secs % 86400;
    t->hour = rem / 3600;
    t->min = rem / 60 % 60;
    t->sec = rem % 60;
    t->weekday = (int)((days + 4) % 7);       /* 1970-01-01 was a Thursday */
    int64_t z = days + 719468;
    int64_t era = z / 146097;
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    t->day = (int)(doy - (153 * mp + 2) / 5 + 1);
    t->month = (int)(mp < 10 ? mp + 3 : mp - 9);
    t->year = (int)(yoe + era * 400 + (t->month <= 2));
}
