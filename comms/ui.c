#include <stdio.h>
#include "hardware/clocks.h"
#include "hardware/pwm.h"
#include "pico/stdlib.h"
#include "pins.h"
#include "ui.h"

#define BUZZER_HZ 2500

static uint slice;

/* Square wave at BUZZER_HZ: drives a passive buzzer, and an active one still sounds. */
void ui_init(void)
{
    gpio_set_function(PIN_BUZZER, GPIO_FUNC_PWM);
    slice = pwm_gpio_to_slice_num(PIN_BUZZER);
    uint32_t wrap = 1000;
    pwm_set_clkdiv(slice, (float)clock_get_hz(clk_sys) / (BUZZER_HZ * (wrap + 1)));
    pwm_set_wrap(slice, wrap);
    pwm_set_gpio_level(PIN_BUZZER, 0);
    pwm_set_enabled(slice, true);
}

void ui_buzzer(int on)
{
    pwm_set_gpio_level(PIN_BUZZER, on ? 500 : 0);
}

void ui_face(uint8_t face)
{
    printf("face %u\n", face);
}
