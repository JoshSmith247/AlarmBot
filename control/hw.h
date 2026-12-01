#pragma once
#include "ctl.h"

void hw_init(void);
void hw_motors(int8_t left, int8_t right);
/* Stops the servo pulses entirely (standby); the next hw_motors call restarts them. */
void hw_motors_off(void);
/* Edge sensors and IMU every call; sonar only when sonar is nonzero. */
void hw_sense(ctl_sense_t *s, int sonar);
/* Battery millivolts, 0 when PIN_BATT is -1. */
uint16_t hw_batt_mv(void);
