#include <stdio.h>
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "pico/stdlib.h"
#include "bus.h"
#include "hw.h"
#include "pins.h"

#define IMU_OUTX_XL 0x28
#define IMU_CTRL1_XL 0x10
#define IMU_WHO 0x0F

static uint8_t imu_addr;

static void servo_init(uint pin)
{
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint s = pwm_gpio_to_slice_num(pin);
    pwm_set_clkdiv(s, clock_get_hz(clk_sys) / 1e6f);
    pwm_set_wrap(s, 19999);
    pwm_set_enabled(s, true);
}

static void in_pin(uint pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
}

static void out_pin(uint pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
}

/* Write reg, then read n bytes, as one locked transaction on the shared bus. */
static int imu_read(uint8_t addr, uint8_t reg, uint8_t *v, size_t n)
{
    bus_lock();
    int ok = i2c_write_timeout_us(BUS_I2C, addr, &reg, 1, true, BUS_TIMEOUT_US) == 1 &&
             i2c_read_timeout_us(BUS_I2C, addr, v, n, false, BUS_TIMEOUT_US) == (int)n;
    bus_unlock();
    return ok;
}

/* The bus itself is set up by bus_init() before this runs. */
void hw_init(void)
{
    servo_init(PIN_SERVO_L);
    servo_init(PIN_SERVO_R);
    hw_motors(0, 0);

    in_pin(PIN_EDGE_L);
    in_pin(PIN_EDGE_R);
    out_pin(PIN_TRIG_L);
    in_pin(PIN_ECHO_L);
    out_pin(PIN_TRIG_R);
    in_pin(PIN_ECHO_R);

    for (uint8_t a = 0x6A; a <= 0x6B && !imu_addr; a++) {
        uint8_t who;
        if (imu_read(a, IMU_WHO, &who, 1) && who) {
            uint8_t cfg[2] = {IMU_CTRL1_XL, 0x40};
            bus_lock();
            i2c_write_timeout_us(BUS_I2C, a, cfg, 2, false, BUS_TIMEOUT_US);
            bus_unlock();
            imu_addr = a;
        }
    }
    printf(imu_addr ? "imu at 0x%02x\n" : "imu not found\n", imu_addr);

#if PIN_BATT >= 0
    adc_init();
    adc_gpio_init(PIN_BATT);
#endif
}

static void servo_us(uint pin, int speed, int sign)
{
    pwm_set_gpio_level(pin, 1500 + sign * speed * 8);
}

void hw_motors(int8_t left, int8_t right)
{
    servo_us(PIN_SERVO_L, left, MOTOR_SIGN_L);
    servo_us(PIN_SERVO_R, right, MOTOR_SIGN_R);
}

static uint16_t sonar_cm(uint trig, uint echo)
{
    gpio_put(trig, 1);
    sleep_us(10);
    gpio_put(trig, 0);
    uint64_t t = time_us_64();
    while (!gpio_get(echo))
        if (time_us_64() - t > 2000)
            return SONAR_NONE;
    t = time_us_64();
    while (gpio_get(echo))
        if (time_us_64() - t > 12000)
            return SONAR_NONE;
    return (time_us_64() - t) / 58;
}

void hw_motors_off(void)
{
    pwm_set_gpio_level(PIN_SERVO_L, 0);
    pwm_set_gpio_level(PIN_SERVO_R, 0);
}

uint16_t hw_batt_mv(void)
{
#if PIN_BATT >= 0
    adc_select_input(PIN_BATT - 26);
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++)
        sum += adc_read();
    /* 12-bit ADC against the 3.3 V reference */
    return (uint16_t)((uint64_t)sum * 3300 * BATT_SCALE_X1000 / (16 * 4095 * 1000));
#else
    return 0;
#endif
}

void hw_sense(ctl_sense_t *s, int sonar)
{
    static uint8_t turn;
    s->edge_l = gpio_get(PIN_EDGE_L) == EDGE_ACTIVE;
    s->edge_r = gpio_get(PIN_EDGE_R) == EDGE_ACTIVE;

    /* One ping every third 20 ms tick, left and right in turn, so each echo has 60 ms to die
     * away before the other sensor listens. Each side is refreshed every 120 ms. */
    if (!sonar) {
        s->dist_cm[0] = s->dist_cm[1] = SONAR_NONE;
    } else if (turn % 3 == 0) {
        if (turn % 6 == 0)
            s->dist_cm[0] = sonar_cm(PIN_TRIG_L, PIN_ECHO_L);
        else
            s->dist_cm[1] = sonar_cm(PIN_TRIG_R, PIN_ECHO_R);
    }
    turn = (turn + 1) % 6;

    uint8_t b[6];
    if (imu_addr && imu_read(imu_addr, IMU_OUTX_XL, b, 6)) {
        for (int i = 0; i < 3; i++)
            s->acc[i] = (int16_t)(b[2 * i] | b[2 * i + 1] << 8);
    }
}
