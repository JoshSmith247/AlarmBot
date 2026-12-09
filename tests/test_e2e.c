/* The whole bot's logic together: the alarm side (app/cmd/sched, core 0) and motion control
 * (ctl/fsm/lift, core 1) exchanging the real protocol frames, in 20 ms ticks, with fake sensors.
 * Cutting the "wire" stands in for one core hanging. */
#include <string.h>
#include "check.h"
#include "cmd.h"
#include "ctl.h"
#include "messages.h"

typedef struct {
    uint8_t buf[4096];
    size_t n;
} pipe_t;

static pipe_t to_ctl, to_app;
static int wire_cut, buzzer;
static uint8_t face;
static char said[4096];

static void push(pipe_t *p, uint8_t type, const uint8_t *pl, uint8_t len)
{
    if (wire_cut)
        return;
    p->n += proto_encode(type, pl, len, p->buf + p->n);
}
static void app_send(uint8_t t, const uint8_t *p, uint8_t l) { push(&to_ctl, t, p, l); }
static void ctl_send(uint8_t t, const uint8_t *p, uint8_t l) { push(&to_app, t, p, l); }
static void set_buzzer(int on) { buzzer = on; }
static void set_face(uint8_t f) { face = f; }
static void say(const char *m)
{
    strcat(said, m);
    strcat(said, ";");
}

static app_t app;
static ctl_t ctl;
static proto_rx_t rx_c, rx_a;
static ctl_sense_t sense;
static uint32_t now, base_local;
static int8_t left, right;

static void tick(void)
{
    proto_msg_t m;
    for (size_t i = 0; i < to_ctl.n; i++)
        if (proto_feed(&rx_c, to_ctl.buf[i], &m) == 1)
            ctl_rx(&ctl, &m, now);
    to_ctl.n = 0;
    for (size_t i = 0; i < to_app.n; i++)
        if (proto_feed(&rx_a, to_app.buf[i], &m) == 1)
            app_rx(&app, &m, now);
    to_app.n = 0;
    ctl_tick(&ctl, &sense, now, &left, &right);
    app_tick(&app, base_local + now / 1000, now);
    now += 20;
}

static void run_ms(uint32_t ms)
{
    for (uint32_t end = now + ms; now < end;)
        tick();
}

static void flat(void)
{
    sense.acc[0] = 0;
    sense.acc[1] = 0;
    sense.acc[2] = 16393;
}

static void pick_up(void)
{
    sense.acc[1] = 12000;
    sense.acc[2] = 11000;
}

/* Fresh boards; local clock starts at the given local time. */
static void boot(uint32_t local)
{
    memset(&to_ctl, 0, sizeof to_ctl);
    memset(&to_app, 0, sizeof to_app);
    rx_c = rx_a = (proto_rx_t){0};
    wire_cut = buzzer = 0;
    said[0] = 0;
    now = 0;
    base_local = local;
    app_init(&app, &(app_io_t){app_send, set_buzzer, set_face, say});
    ctl_init(&ctl, ctl_send);
    sense = (ctl_sense_t){.dist_cm = {SONAR_NONE, SONAR_NONE}, .batt_mv = 5800};
    flat();
}

#define TUE 1796083200u /* 2026-12-01 local midnight, a Tuesday */

static void wake_flee_catch(void)
{
    boot(TUE + 7 * 3600 + 29 * 60 + 56);
    CHECK(cmd_run(&app, "set 07:30 -MTWTF-", now) == 0);
    CHECK(cmd_run(&app, "speed 70", now) == 0);
    run_ms(2000);
    CHECK(!app.ringing && !buzzer && ctl.fsm.state == ST_IDLE && left == 0);
    CHECK(strstr(said, "motion board ok;") != NULL);
    CHECK(app.batt_mv == 5800); /* battery reading crossed the wire */

    run_ms(3000);
    CHECK(app.ringing && face == FACE_ANGRY);
    CHECK(ctl.fsm.state == ST_FLEEING && app.ctl_state == ST_FLEEING);
    CHECK(left == 70 && right == 70);

    /* edge, back off, turn, run */
    sense.edge_l = 1;
    run_ms(40);
    sense.edge_l = 0;
    CHECK(left < 0 && right < 0);
    CHECK(app.flags_seen & FL_EDGE);
    run_ms(420);
    CHECK(left > 0 && right < 0);
    run_ms(540);
    CHECK(left == 70 && right == 70);

    /* obstacle on the left: back off, turn right */
    sense.dist_cm[0] = 12;
    run_ms(40);
    sense.dist_cm[0] = SONAR_NONE;
    CHECK(left < 0 && right < 0);
    CHECK(app.flags_seen & FL_OBSTACLE);
    run_ms(420);
    CHECK(left > 0 && right < 0);
    run_ms(540);

    /* obstacle on the right: back off, turn left */
    sense.dist_cm[1] = 12;
    run_ms(40);
    sense.dist_cm[1] = SONAR_NONE;
    CHECK(left < 0 && right < 0);
    run_ms(420);
    CHECK(left < 0 && right > 0);
    run_ms(540);

    /* picked up: caught, everything stops */
    pick_up();
    run_ms(400);
    CHECK(!app.ringing && !buzzer && face == FACE_HAPPY && strstr(said, "caught;"));
    CHECK(ctl.fsm.state == ST_IDLE && left == 0 && right == 0);
    flat();
    run_ms(HAPPY_MS);
    CHECK(face == FACE_AWAKE);
}

static void weekend_is_quiet(void)
{
    boot(TUE + 4 * 86400 + 7 * 3600 + 29 * 60); /* Saturday */
    cmd_run(&app, "set 07:30 -MTWTF-", now);
    run_ms(120000);
    CHECK(!app.ringing && ctl.fsm.state == ST_IDLE);
}

static void wire_cut_mid_alarm(void)
{
    boot(TUE + 12 * 3600);
    run_ms(2000);
    cmd_run(&app, "ring", now);
    run_ms(1000);
    CHECK(ctl.fsm.state == ST_FLEEING);
    wire_cut = 1;
    run_ms(4000);
    CHECK(ctl.fsm.state == ST_FAULT && left == 0 && right == 0); /* motors stop */
    CHECK(app.ringing && strstr(said, "motion board lost;"));     /* buzzer keeps going, server told */
    wire_cut = 0;
    run_ms(2500);
    CHECK(ctl.fsm.state == ST_FLEEING && left == DEFAULT_SPEED); /* comms restarts it */
    CHECK(strstr(said, "motion board lost;motion board ok;") != NULL);
}

static void snooze_then_catch(void)
{
    boot(TUE + 12 * 3600);
    cmd_run(&app, "snoozemin 1", now);
    run_ms(2000);
    cmd_run(&app, "ring", now);
    run_ms(1000);
    CHECK(left == DEFAULT_SPEED);
    cmd_run(&app, "snooze", now);
    run_ms(200);
    CHECK(!app.ringing && !buzzer && face == FACE_SLEEPY);
    CHECK(ctl.fsm.state == ST_IDLE && left == 0); /* the bot stops for the snooze */
    pick_up();
    run_ms(400);
    CHECK(app.snoozing); /* picking up an idle bot during the snooze does not end it */
    flat();
    run_ms(60000);
    CHECK(app.ringing && ctl.fsm.state == ST_FLEEING); /* rings and runs again */
    pick_up();
    run_ms(400);
    CHECK(!app.ringing && !app.snoozing && face == FACE_HAPPY);
}

static void gives_up_and_low_battery(void)
{
    boot(TUE + 12 * 3600);
    run_ms(2000);
    CHECK(cmd_run(&app, "ring now", now) == -1);
    CHECK(cmd_run(&app, "ring\r", now) == 0);
    CHECK(buzzer == 1);
    run_ms(500);
    CHECK(buzzer == 0);
    run_ms(400);
    CHECK(buzzer == 1);
    run_ms(RING_MAX_MS);
    CHECK(!app.ringing && !buzzer && ctl.fsm.state == ST_IDLE && left == 0 && strstr(said, "timeout;"));

    sense.batt_mv = 4400;
    run_ms(1000);
    CHECK(app.batt_mv == 4400 && (app.ctl_flags & FL_LOW_BATT) && strstr(said, "battery low;"));
}

int main(void)
{
    RUN(wake_flee_catch);
    RUN(weekend_is_quiet);
    RUN(wire_cut_mid_alarm);
    RUN(snooze_then_catch);
    RUN(gives_up_and_low_battery);
    return check_done("e2e");
}
