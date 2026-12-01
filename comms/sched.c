#include "sched.h"

#define MAX_STEP_S (2 * 3600) /* bigger jumps (first sync, clock fixes) never fire */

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
    if (day == s->last_day || prev >= at || at > local_s)
        return 0;
    s->last_day = day;
    return 1;
}
