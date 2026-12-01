#pragma once
#include <stdint.h>
#include "app.h"

#define VIEW_W 128
#define VIEW_H 64
#define VIEW_BYTES (VIEW_W * VIEW_H / 8) /* SSD1306 layout: 8 pages of 128 columns, bit 0 at the top */

/* Draws the OLED screen. The top 16 rows are the yellow band on two-colour modules:
 *   ALARM 07:30 -MTWTF-
 *   BAT 5.6V        WIFI
 *   big clock
 *   NEXT TUE 07:30 / WAKE UP! / SNOOZE UNTIL 07:39
 * local_s is 0 when the clock is not set; wifi is the Wi-Fi link state. */
void view_draw(uint8_t fb[VIEW_BYTES], const app_t *a, uint32_t local_s, uint32_t now, int wifi);

/* Text in the 5x7 font, scaled; returns the x after the last character. Lowercase prints as uppercase. */
int view_text(uint8_t fb[VIEW_BYTES], int x, int y, const char *s, int scale);
