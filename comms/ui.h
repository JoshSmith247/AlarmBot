#pragma once
#include <stdint.h>

void ui_init(void);
void ui_buzzer(int on);
void ui_face(uint8_t face);
/* Animates the eyes; call often. Only sends frames that changed. */
void ui_tick(uint32_t now);
/* Sends a VIEW_BYTES framebuffer to the OLED if it differs from the last one. */
void ui_screen(const uint8_t *fb);
