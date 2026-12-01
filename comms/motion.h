#pragma once
#include <stdint.h>
#include "protocol.h"

/* Motion control (servos, sonar, edge sensors, IMU) runs on core 1. The alarm side on core 0
 * talks to it with the same messages the two boards used to send over serial (docs/protocol.md),
 * passed through queues. Heartbeats still run, so either side notices if the other one hangs. */
void motion_start(void);
void motion_send(uint8_t type, const uint8_t *payload, uint8_t len); /* core 0 to core 1 */
int motion_receive(proto_msg_t *msg);                                /* core 1 to core 0; 1 when msg is filled */
uint32_t motion_beats(void); /* counts core 1 control ticks, for the watchdog */
