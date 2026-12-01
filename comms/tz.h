#pragma once
#include <stdint.h>

/* Daylight saving rules for TZ_DST in config.h. */
#define TZ_DST_NONE 0
#define TZ_DST_US 1 /* 2nd Sunday of March 02:00 local to 1st Sunday of November 02:00 local */
#define TZ_DST_EU 2 /* last Sunday of March to last Sunday of October, 01:00 UTC */

/* Seconds to add to UTC for local time: std_offset_s, plus an hour while DST is in effect. */
int32_t tz_offset(uint32_t utc, int32_t std_offset_s, int rule);
