#pragma once
#include "hardware/i2c.h"

/* The I2C bus the OLED (core 0) and the IMU (core 1) share. Hold the lock for each transaction. */
#define BUS_I2C i2c0
#define BUS_TIMEOUT_US 20000

void bus_init(void); /* once, on core 0, before the motion core starts */
void bus_lock(void);
void bus_unlock(void);
