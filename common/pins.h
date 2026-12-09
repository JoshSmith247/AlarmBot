#pragma once

/* One Pico 2 W. Pin map from the engineer's block diagram (Dec 2026), plus a second edge sensor and a second sonar.
 * The 74AHCT125 lifts the servo pulses and the LED data to 5 V; everything else is 3.3 V. */

#define PIN_SERVO_L 2 /* through the 74AHCT125 */
#define PIN_SERVO_R 3
#define MOTOR_SIGN_L 1 /* the servos face opposite ways; flip a sign if that wheel runs backwards */
#define MOTOR_SIGN_R -1

#define PIN_I2C_SDA 4 /* I2C0, shared by the OLED and the IMU */
#define PIN_I2C_SCL 5
#define OLED_ADDR 0x3C
#define PIN_IMU_INT 11 /* IMU INT1; wired but not used */

#define PIN_EYES 6 /* LED data through the 74AHCT125: left eye panel, then the right one chained after it */

#define PIN_TRIG_L 7 /* HC-SR04P, left of the face, angled left */
#define PIN_ECHO_L 8
#define PIN_TRIG_R 13 /* HC-SR04P, right of the face, angled right */
#define PIN_ECHO_R 14

#define PIN_EDGE_L 9 /* TCRT5000 digital outputs */
#define PIN_EDGE_R 12
#define EDGE_ACTIVE 1 /* level that means "no floor below" */

#define PIN_BUZZER 10 /* 2N3904 low-side switch */
#define BUZZER_ON 1   /* level that sounds the buzzer */

/* Battery sense: an ADC pin (26-28) behind a divider, or -1 when not fitted.
 * BATT_SCALE_X1000 is battery volts per ADC-pin volt, times 1000 (2000 for a 2:1 divider). */
#define PIN_BATT -1
#define BATT_SCALE_X1000 2000

#ifndef EYES_LEFT_FIRST
#define EYES_LEFT_FIRST 1 /* 0 if the right eye's panel is first in the chain */
#endif
#ifndef EYES_SERPENTINE
#define EYES_SERPENTINE 1 /* 8x8 panels wired in a zigzag; 0 for row-by-row */
#endif
#ifndef EYES_ROTATE180
#define EYES_ROTATE180 0 /* 1 if the panels are mounted upside down */
#endif
#ifndef EYES_LEVEL
#define EYES_LEVEL 8 /* brightest channel value, 0-255; kept dim on purpose */
#endif
