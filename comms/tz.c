#include "tz.h"

/* Days since 1970-01-01 for a civil date (Howard Hinnant's days_from_civil). */
static int32_t days_from_civil(int32_t y, int32_t m, int32_t d)
{
    y -= m <= 2;
    int32_t era = y / 400;
    int32_t yoe = y - era * 400;
    int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int32_t year_of(int32_t days)
{
    int32_t z = days + 719468;
    int32_t era = z / 146097;
    int32_t doe = z - era * 146097;
    int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int32_t mp = (5 * doy + 2) / 153;
    return yoe + era * 400 + (mp >= 10);
}

/* 1970-01-01 was a Thursday; returns 0 for Sunday. */
static int32_t weekday(int32_t days)
{
    return (days + 4) % 7;
}

static int32_t nth_sunday(int32_t y, int32_t m, int32_t n)
{
    int32_t first = days_from_civil(y, m, 1);
    return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}

static int32_t last_sunday(int32_t y, int32_t m)
{
    int32_t last = days_from_civil(y + (m == 12), m == 12 ? 1 : m + 1, 1) - 1;
    return last - weekday(last);
}

int32_t tz_offset(uint32_t utc, int32_t std_offset_s, int rule)
{
    int64_t t = utc;
    int32_t y = year_of((int32_t)((t + std_offset_s) / 86400));
    int64_t start, end;
    if (rule == TZ_DST_US) {
        start = (int64_t)nth_sunday(y, 3, 2) * 86400 + 2 * 3600 - std_offset_s;
        end = (int64_t)nth_sunday(y, 11, 1) * 86400 + 2 * 3600 - (std_offset_s + 3600);
    } else if (rule == TZ_DST_EU) {
        start = (int64_t)last_sunday(y, 3) * 86400 + 3600;
        end = (int64_t)last_sunday(y, 10) * 86400 + 3600;
    } else {
        return std_offset_s;
    }
    return std_offset_s + (t >= start && t < end ? 3600 : 0);
}
