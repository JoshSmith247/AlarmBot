#pragma once
#include <stdint.h>

/* The alarm and its settings, kept in the last flash sector so they survive a power
 * cut even if the server is unreachable at boot. */
typedef struct {
    uint16_t minute;
    uint8_t days, enabled, speed, snooze_min;
} store_t;

/* Returns 1 and fills s when a valid record is stored. */
int store_load(store_t *s);
void store_save(const store_t *s);
