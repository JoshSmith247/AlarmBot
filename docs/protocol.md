# Core-to-core protocol

The alarm side (core 0, "comms") and motion control (core 1, "control") exchange these messages through two queues in `comms/motion.c`. They were designed for a serial wire between two boards, which is why they have a frame format and CRC; on one chip the queues carry the decoded messages and the framing is used only by the host tests (`tests/test_e2e.c`) and would be used again if the boards were ever split.

Frame: `SOF 0xA5 | type | len | payload[len] | crc16`

CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over `type`, `len` and `payload`, sent big-endian. Max payload 32 bytes.

| Type | Name | Direction | Payload |
|---|---|---|---|
| 0x01 | HEARTBEAT | both | none, sent every 1 s |
| 0x10 | ALARM_START | comms to control | `[speed 0-100]`, empty means 60 |
| 0x11 | ALARM_STOP | either | none |
| 0x20 | STATE | control to comms | `[state, flags, mV lo, mV hi]`, on change and every 500 ms. mV is battery millivolts, 0 when not measured. The older 2-byte form is still accepted |

Either side treats three missed heartbeats as a dead link, which on one chip means the other core has hung. The watchdog then resets the chip.

States: 0 idle, 1 fleeing, 2 caught (picked up), 3 fault (the other core stopped answering). Flags: 1 edge, 2 obstacle, 4 lifted, 8 low battery.

Flow: comms sends ALARM_START when the alarm time hits and repeats it every second until control reports fleeing. Control reports caught when the IMU sees a pick-up, comms then silences the buzzer and sends ALARM_STOP. A fault stops the motors until heartbeats resume.
