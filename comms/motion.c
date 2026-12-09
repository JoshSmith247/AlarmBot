#include <stdio.h>
#include <string.h>
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "ctl.h"
#include "hw.h"
#include "messages.h"
#include "motion.h"

/* Standby after this long idle: no sonar pings and no servo pulses. Edge sensors and the IMU
 * keep running, so ALARM_START wakes it within one tick. */
#define STANDBY_MS 10000
#define TICK_MS 20
#define QUEUE_LEN 16

static queue_t to_motion, to_app;
static volatile uint32_t beats;

/* A full queue means the other core has stopped reading; its heartbeat check will notice. */
static void put(queue_t *q, uint8_t type, const uint8_t *p, uint8_t len)
{
    if (len > PROTO_MAX_PAYLOAD)
        return;
    proto_msg_t m = {.type = type, .len = len};
    if (len)
        memcpy(m.payload, p, len);
    queue_try_add(q, &m);
}

void motion_send(uint8_t type, const uint8_t *p, uint8_t len)
{
    put(&to_motion, type, p, len);
}

static void ctl_send(uint8_t type, const uint8_t *p, uint8_t len)
{
    put(&to_app, type, p, len);
}

int motion_receive(proto_msg_t *msg)
{
    return queue_try_remove(&to_app, msg);
}

uint32_t motion_beats(void)
{
    return beats;
}

static void core1_main(void)
{
    multicore_lockout_victim_init(); /* lets core 0 pause this core while it writes flash */
    hw_init();

    ctl_t ctl;
    ctl_init(&ctl, ctl_send);
    ctl_sense_t s = {.dist_cm = {SONAR_NONE, SONAR_NONE}, .acc = {0, 0, 16393}};
    proto_msg_t msg;
    uint32_t next = 0, next_batt = 0, next_log = 0, active_until = STANDBY_MS;
    uint8_t logged_state = 0xFF, logged_flags = 0xFF;

    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        while (queue_try_remove(&to_motion, &msg))
            ctl_rx(&ctl, &msg, now);
        if ((int32_t)(now - next) >= 0) {
            next = now + TICK_MS;
            int8_t l, r;
            if (ctl.fsm.state != ST_IDLE)
                active_until = now + STANDBY_MS;
            int active = (int32_t)(active_until - now) > 0;
            if ((int32_t)(now - next_batt) >= 0) {
                next_batt = now + 1000;
                s.batt_mv = hw_batt_mv();
            }
            hw_sense(&s, active);
#ifdef LOG_IMU
            static uint8_t n;
            if (++n % 10 == 0)
                printf("acc %d %d %d\n", s.acc[0], s.acc[1], s.acc[2]);
#endif
            ctl_tick(&ctl, &s, now, &l, &r);
            if (active)
                hw_motors(l, r);
            else
                hw_motors_off();
            if (ctl.fsm.state != logged_state || ctl.last_flags != logged_flags || (int32_t)(now - next_log) >= 0) {
                next_log = now + 10000;
                logged_state = ctl.fsm.state;
                logged_flags = ctl.last_flags;
                printf("motion: state %u flags %u sonar %u %u edges %u%u%s\n", ctl.fsm.state, ctl.last_flags, s.dist_cm[0], s.dist_cm[1], s.edge_l, s.edge_r,
                       active ? "" : " standby");
            }
            beats++;
        }
        busy_wait_us(500);
    }
}

void motion_start(void)
{
    queue_init(&to_motion, sizeof(proto_msg_t), QUEUE_LEN);
    queue_init(&to_app, sizeof(proto_msg_t), QUEUE_LEN);
    multicore_launch_core1(core1_main);
}
