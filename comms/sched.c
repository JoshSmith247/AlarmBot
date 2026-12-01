#include "sched.h"

#define MAX_STEP_S (2 * 3600) /* bigger jumps (first sync, clock fixes) never fire */

int sched_weekday(uint32_t local_s)
{
    return (int)((local_s / 86400 + 4) % 7); /* 1970-01-01 was a Thursday */
}

int sched_due(sched_t *s, uint32_t local_s)
{
    if (local_s < 1700000000u) {
        s->prev = 0;
        return 0;
    }
    uint32_t prev = s->prev;
    s->prev = local_s;
    if (!s->enabled || !prev || local_s <= prev || local_s - prev > MAX_STEP_S)
        return 0;
    uint32_t day = local_s / 86400;
    uint32_t at = day * 86400 + s->minute * 60u;
    if (day == s->last_day || prev >= at || at > local_s || !(s->days >> sched_weekday(local_s) & 1))
        return 0;
    s->last_day = day;
    return 1;
}

uint32_t sched_next(const sched_t *s, uint32_t local_s)
{
    if (!s->enabled || !(s->days & SCHED_EVERY_DAY) || local_s < 1700000000u)
        return 0;
    for (uint32_t d = 0; d < 8; d++) {
        uint32_t at = (local_s / 86400 + d) * 86400 + s->minute * 60u;
        if (at > local_s && (s->days >> sched_weekday(at) & 1))
            return at;
    }
    return 0;
}
