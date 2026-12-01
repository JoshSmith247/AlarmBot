#include "app.h"
#include "eyes.h"
#include "messages.h"

/* Left eye, one byte per row from the top, bit 7 on the left (the outer side). */
static const uint8_t open_eye[8] = {0x3C, 0x7E, 0xFF, 0xE7, 0xE7, 0xFF, 0x7E, 0x3C};
static const uint8_t closed_eye[8] = {0x00, 0x00, 0x00, 0x00, 0xFF, 0x7E, 0x00, 0x00};
static const uint8_t angry_eye[8] = {0x80, 0xE0, 0xF8, 0xFE, 0xE7, 0xE7, 0x7E, 0x3C};
static const uint8_t happy_eye[8] = {0x00, 0x00, 0x3C, 0x7E, 0xE7, 0xC3, 0x00, 0x00};
static const uint8_t sleepy_eye[8] = {0x00, 0x00, 0x00, 0xFF, 0xFF, 0xE7, 0x7E, 0x3C};

#define BLINK_EVERY_MS 4000
#define BLINK_MS 150

/* r, g, b as fractions of level, out of 4 */
static uint32_t colour(uint8_t level, int r, int g, int b)
{
    return (uint32_t)(level * g / 4) << 16 | (uint32_t)(level * r / 4) << 8 | (uint32_t)(level * b / 4);
}

uint32_t eyes_render(uint8_t face, uint32_t now, int right, int options, uint8_t level, uint32_t px[EYE_PIXELS])
{
    const uint8_t *shape = open_eye;
    uint32_t on = colour(level, 2, 3, 4), frame = face * 4u;
    if (face == FACE_AWAKE && now % BLINK_EVERY_MS < BLINK_MS) {
        shape = closed_eye;
        frame += 1;
    } else if (face == FACE_ANGRY) {
        shape = angry_eye;
        int bright = now / BEEP_MS % 2 == 0;
        on = bright ? colour(level, 4, 0, 0) : colour(level, 1, 0, 0);
        frame += bright;
    } else if (face == FACE_HAPPY) {
        shape = happy_eye;
        on = colour(level, 0, 4, 1);
    } else if (face == FACE_SLEEPY) {
        shape = sleepy_eye;
        on = colour(level, 1, 1, 3);
    }

    for (int row = 0; row < 8; row++)
        for (int col = 0; col < 8; col++) {
            int bit = right ? col : 7 - col; /* mirror the right eye */
            int r = row, c = col;
            if (options & EYES_ROT180) {
                r = 7 - row;
                c = 7 - col;
            }
            if ((options & EYES_SERP) && (r & 1))
                c = 7 - c;
            px[r * 8 + c] = shape[row] >> bit & 1 ? on : 0;
        }
    return frame;
}
