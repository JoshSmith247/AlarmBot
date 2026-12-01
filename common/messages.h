#pragma once

/* STATE payload: [state, flags, battery mV low, battery mV high]; mV is 0 when not measured.
 * Receivers accept the older 2-byte form. ALARM_START payload: [speed 0-100], empty means default. */
enum { ST_IDLE, ST_FLEEING, ST_CAUGHT, ST_FAULT };
enum { FL_EDGE = 1, FL_OBSTACLE = 2, FL_LIFTED = 4, FL_LOW_BATT = 8 };

#define DEFAULT_SPEED 60
#define DEFAULT_SNOOZE_MIN 9
#define HEARTBEAT_MS 1000
#define RING_MAX_MS 300000
#define BEEP_MS 400
#define HAPPY_MS 5000 /* how long the happy face shows after a catch */
#define LINK_TIMEOUT_MS 3000
