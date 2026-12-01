#pragma once
#include <stdint.h>

#define EYE_PIXELS 64
#define EYES_SERP 1 /* option bits */
#define EYES_ROT180 2

/* Fills px with one eye's 8x8 frame, in the panel's wiring order, as 0x00GGRRBB words
 * (WS2812 order). The right eye mirrors the left. Awake eyes blink every few seconds,
 * angry eyes flash with the buzzer. level is the brightest channel value. Returns a
 * number that changes whenever the frame does, so callers can skip unchanged frames. */
uint32_t eyes_render(uint8_t face, uint32_t now, int right, int options, uint8_t level, uint32_t px[EYE_PIXELS]);
