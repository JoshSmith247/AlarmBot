#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "bus.h"
#include "pins.h"

static mutex_t lock;

void bus_init(void)
{
    mutex_init(&lock);
    i2c_init(BUS_I2C, 400000);
    gpio_set_function(PIN_I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_I2C_SDA); /* the modules have their own pull-ups too */
    gpio_pull_up(PIN_I2C_SCL);
}

void bus_lock(void)
{
    mutex_enter_blocking(&lock);
}

void bus_unlock(void)
{
    mutex_exit(&lock);
}
