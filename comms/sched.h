#pragma once
#include <stdint.h>

#define SCHED_EVERY_DAY 0x7F /* bit 0 Sunday .. bit 6 Saturday */

typedef struct {
    uint16_t minute;
    uint8_t enabled, days;
    uint32_t last_day, prev;
} sched_t;

/* local_s is local seconds since 1970, 0 when the clock is not set. Call it often.
 * Fires when local time crosses the alarm minute on an enabled weekday, at most once
 * per day, so a minute skipped by the spring DST jump still fires and the autumn
 * repeat does not. It does not fire for an alarm time that passed while the clock was unset. */
int sched_due(sched_t *s, uint32_t local_s);

/* Local seconds of the next alarm after local_s, or 0 if none is scheduled. */
uint32_t sched_next(const sched_t *s, uint32_t local_s);

/* 0 = Sunday. */
int sched_weekday(uint32_t local_s);
