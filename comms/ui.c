#include <stdio.h>
#include <string.h>
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "bus.h"
#include "eyes.h"
#include "pins.h"
#include "ui.h"
#include "view.h"
#include "ws2812.pio.h"

static PIO pio = pio0;
static uint sm;
static uint8_t face, oled_ok;
static uint32_t last_frame = 0xFFFFFFFF;
static uint8_t shown[VIEW_BYTES];

/* One locked write on the bus the IMU shares. */
static int oled_write(const uint8_t *buf, size_t n)
{
    bus_lock();
    int ok = i2c_write_timeout_us(BUS_I2C, OLED_ADDR, buf, n, false, BUS_TIMEOUT_US) == (int)n;
    bus_unlock();
    return ok;
}

static int oled_cmds(const uint8_t *c, size_t n)
{
    uint8_t buf[32] = {0x00}; /* control byte: commands follow */
    memcpy(buf + 1, c, n);
    return oled_write(buf, n + 1);
}

static void oled_init(void)
{
    static const uint8_t init[] = {
        0xAE,       /* display off */
        0xD5, 0x80, /* clock divide */
        0xA8, 0x3F, /* 64 rows */
        0xD3, 0x00, /* no offset */
        0x40,       /* start line 0 */
        0x8D, 0x14, /* charge pump on */
        0x20, 0x02, /* page addressing: each row of 8 pixels is placed on its own */
        0xA1, 0xC8, /* column 127 at SEG0, scan COM63 to 0: right way up */
        0xDA, 0x12, /* COM pins for 128x64 */
        0x81, 0xCF, /* contrast */
        0xD9, 0xF1, /* precharge */
        0xDB, 0x40, /* VCOMH */
        0xA4, 0xA6, /* show RAM, not inverted */
        0xAF,       /* display on */
    };
    oled_ok = oled_cmds(init, sizeof init);
    printf(oled_ok ? "oled ok\n" : "oled not found\n");
    memset(shown, 0xFF, sizeof shown); /* force the first frame */
}

/* Sends only the 8-pixel rows (pages) that changed. Each page is addressed on its own,
 * so a failed write can only spoil that page, and it is retried on the next call. */
void ui_screen(const uint8_t *fb)
{
    static uint8_t failing;
    if (!oled_ok)
        return;
    uint8_t buf[1 + VIEW_W] = {0x40}; /* control byte: data follows */
    for (int page = 0; page < VIEW_H / 8; page++) {
        const uint8_t *row = fb + page * VIEW_W;
        if (!memcmp(row, shown + page * VIEW_W, VIEW_W))
            continue;
        const uint8_t at[] = {(uint8_t)(0xB0 | page), 0x00, 0x10}; /* page, column 0 */
        memcpy(buf + 1, row, VIEW_W);
        int ok = oled_cmds(at, sizeof at) && oled_write(buf, sizeof buf);
        if (ok)
            memcpy(shown + page * VIEW_W, row, VIEW_W);
        if (ok == failing)
            printf(ok ? "oled ok again\n" : "oled write failed\n");
        failing = !ok;
    }
}

void ui_init(void)
{
    gpio_init(PIN_BUZZER);
    gpio_set_dir(PIN_BUZZER, GPIO_OUT);
    gpio_put(PIN_BUZZER, !BUZZER_ON);

    uint offset = pio_add_program(pio, &ws2812_program);
    sm = pio_claim_unused_sm(pio, true);
    ws2812_program_init(pio, sm, offset, PIN_EYES, 800000);

    oled_init();
}

void ui_buzzer(int on)
{
    gpio_put(PIN_BUZZER, on ? BUZZER_ON : !BUZZER_ON);
}

void ui_face(uint8_t f)
{
    face = f;
}

void ui_tick(uint32_t now)
{
    static const int options = (EYES_SERPENTINE ? EYES_SERP : 0) | (EYES_ROTATE180 ? EYES_ROT180 : 0);
    uint32_t l[EYE_PIXELS], r[EYE_PIXELS];
    uint32_t frame = eyes_render(face, now, 0, options, EYES_LEVEL, l);
    eyes_render(face, now, 1, options, EYES_LEVEL, r);
    if (frame == last_frame)
        return;
    last_frame = frame;
    /* Both panels are chained on one data line: about 4 ms for 128 pixels. */
    const uint32_t *first = EYES_LEFT_FIRST ? l : r, *second = EYES_LEFT_FIRST ? r : l;
    for (int i = 0; i < EYE_PIXELS; i++)
        pio_sm_put_blocking(pio, sm, first[i] << 8);
    for (int i = 0; i < EYE_PIXELS; i++)
        pio_sm_put_blocking(pio, sm, second[i] << 8);
}
