#pragma once
#include <stdint.h>

typedef struct {
    uint16_t minute;
    uint8_t enabled;
    uint32_t last_day, prev;
} sched_t;

/* local_s is local seconds since 1970, 0 when the clock is not set. Call it often.
 * Fires when local time crosses the alarm minute, at most once per day, so a
 * minute skipped by the spring DST jump still fires and the autumn repeat does not.
 * It does not fire for an alarm time that passed while the clock was unset. */
int sched_due(sched_t *s, uint32_t local_s);
