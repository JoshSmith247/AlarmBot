#pragma once
#include <stdint.h>

/* The alarm kept in the last flash sector, so it survives a power cut even if
 * the server is unreachable at boot. Returns 1 and fills both on success. */
int store_load(uint16_t *minute, uint8_t *enabled);
void store_save(uint16_t minute, uint8_t enabled);
