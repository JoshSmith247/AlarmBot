#include <stdio.h>
#include <string.h>
#include "hardware/i2c.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "eyes.h"
#include "pins.h"
#include "ui.h"
#include "view.h"
#include "ws2812.pio.h"

#define OLED_I2C i2c1 /* GP14/15 */
#define I2C_TIMEOUT_US 20000

static PIO pio = pio0;
static uint sm_l, sm_r;
static uint8_t face, oled_ok;
static uint32_t last_frame = 0xFFFFFFFF;
static uint8_t shown[VIEW_BYTES];

static int oled_cmds(const uint8_t *c, size_t n)
{
    uint8_t buf[32] = {0x00}; /* control byte: commands follow */
    memcpy(buf + 1, c, n);
    return i2c_write_timeout_us(OLED_I2C, OLED_ADDR, buf, n + 1, false, I2C_TIMEOUT_US) == (int)(n + 1);
}

static void oled_init(void)
{
    i2c_init(OLED_I2C, 400000);
    gpio_set_function(PIN_OLED_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_OLED_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_OLED_SDA);
    gpio_pull_up(PIN_OLED_SCL);
    static const uint8_t init[] = {
        0xAE,       /* display off */
        0xD5, 0x80, /* clock divide */
        0xA8, 0x3F, /* 64 rows */
        0xD3, 0x00, /* no offset */
        0x40,       /* start line 0 */
        0x8D, 0x14, /* charge pump on */
        0x20, 0x00, /* horizontal addressing */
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

void ui_screen(const uint8_t *fb)
{
    if (!oled_ok || !memcmp(fb, shown, VIEW_BYTES))
        return;
    static const uint8_t window[] = {0x21, 0, 127, 0x22, 0, 7};
    if (!oled_cmds(window, sizeof window))
        return;
    uint8_t buf[1 + 128] = {0x40}; /* control byte: data follows */
    for (int i = 0; i < VIEW_BYTES; i += 128) {
        memcpy(buf + 1, fb + i, 128);
        if (i2c_write_timeout_us(OLED_I2C, OLED_ADDR, buf, sizeof buf, false, I2C_TIMEOUT_US) != (int)sizeof buf)
            return;
    }
    memcpy(shown, fb, VIEW_BYTES);
}

void ui_init(void)
{
    gpio_init(PIN_BUZZER);
    gpio_set_dir(PIN_BUZZER, GPIO_OUT);
    gpio_put(PIN_BUZZER, !BUZZER_ON);

    uint offset = pio_add_program(pio, &ws2812_program);
    sm_l = pio_claim_unused_sm(pio, true);
    sm_r = pio_claim_unused_sm(pio, true);
    ws2812_program_init(pio, sm_l, offset, PIN_EYES_L, 800000);
    ws2812_program_init(pio, sm_r, offset, PIN_EYES_R, 800000);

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
    /* both state machines shift out together: about 2 ms for 64 pixels */
    for (int i = 0; i < EYE_PIXELS; i++) {
        pio_sm_put_blocking(pio, sm_l, l[i] << 8);
        pio_sm_put_blocking(pio, sm_r, r[i] << 8);
    }
}
