/* Control board logic: flee state machine, pick-up detection, ctl (messages, battery). */
#include <string.h>
#include "check.h"
#include "ctl.h"
#include "messages.h"

static const fsm_in_t ok = {.link_ok = 1};

static void fsm_start_and_speed(void)
{
    fsm_t f;
    int8_t l, r;
    fsm_init(&f);
    fsm_step(&f, &ok, 0, &l, &r);
    CHECK(f.state == ST_IDLE && l == 0 && r == 0);
    fsm_start(&f, 0);
    fsm_step(&f, &ok, 20, &l, &r);
    CHECK(f.state == ST_FLEEING && l == DEFAULT_SPEED && r == DEFAULT_SPEED);
    fsm_start(&f, 150);
    CHECK(f.speed == 100);
    fsm_start(&f, 35);
    fsm_step(&f, &ok, 40, &l, &r);
    CHECK(l == 35 && r == 35);
    fsm_stop(&f);
    fsm_step(&f, &ok, 60, &l, &r);
    CHECK(f.state == ST_IDLE && l == 0 && r == 0);
}

/* Runs the fsm with in for ms milliseconds in 20 ms steps from *t. */
static void step_for(fsm_t *f, const fsm_in_t *in, uint32_t *t, uint32_t ms, int8_t *l, int8_t *r)
{
    for (uint32_t end = *t + ms; *t < end; *t += 20)
        fsm_step(f, in, *t, l, r);
}

static void fsm_avoids_edges_and_obstacles(void)
{
    fsm_t f;
    int8_t l, r;
    uint32_t t = 0;
    fsm_init(&f);
    fsm_start(&f, 60);
    fsm_in_t edge_l = ok, edge_r = ok, wall = ok, wall_r = ok, both = ok;
    edge_l.edge_l = 1;
    edge_r.edge_r = 1;
    wall.obstacle_l = 1;
    wall_r.obstacle_r = 1;
    both.edge_l = 1;
    both.obstacle_r = 1;

    step_for(&f, &edge_l, &t, 20, &l, &r);
    CHECK(l == -60 && r == -60); /* back off */
    step_for(&f, &ok, &t, 400, &l, &r);
    CHECK(l == 60 && r == -60); /* left edge: turn right */
    step_for(&f, &ok, &t, 500, &l, &r);
    CHECK(l == 60 && r == 60); /* and run again */

    step_for(&f, &edge_r, &t, 20, &l, &r);
    step_for(&f, &ok, &t, 400, &l, &r);
    CHECK(l == -60 && r == 60); /* right edge: turn left */
    step_for(&f, &ok, &t, 500, &l, &r);

    step_for(&f, &wall_r, &t, 20, &l, &r);
    CHECK(l == -60 && r == -60);
    step_for(&f, &ok, &t, 400, &l, &r);
    CHECK(l == -60 && r == 60); /* obstacle on the right: turn left */
    step_for(&f, &ok, &t, 500, &l, &r);

    step_for(&f, &both, &t, 20, &l, &r);
    step_for(&f, &ok, &t, 400, &l, &r);
    CHECK(l == 60 && r == -60); /* the edge wins: away from the left edge, even with a wall on the right */
    step_for(&f, &ok, &t, 500, &l, &r);

    step_for(&f, &wall, &t, 20, &l, &r);
    CHECK(l == -60 && r == -60);
    step_for(&f, &ok, &t, 20, &l, &r);
    step_for(&f, &ok, &t, 380, &l, &r);
    CHECK(l == 60 && r == -60); /* obstacle on the left: turn right */
    step_for(&f, &ok, &t, 500, &l, &r);

    step_for(&f, &wall, &t, 20, &l, &r);
    CHECK(l == -60 && r == -60);
    /* an edge seen while already backing off does not restart the manoeuvre */
    step_for(&f, &edge_l, &t, 200, &l, &r);
    step_for(&f, &ok, &t, 200, &l, &r);
    CHECK(l != -60 || r != -60);
}

static void fsm_fault_and_caught(void)
{
    fsm_t f;
    int8_t l, r;
    fsm_in_t lost = {0}, lifted = ok;
    lifted.lifted = 1;
    fsm_init(&f);
    fsm_step(&f, &lost, 0, &l, &r);
    CHECK(f.state == ST_IDLE); /* an idle bot with no link stays idle */
    fsm_start(&f, 60);
    fsm_step(&f, &lost, 20, &l, &r);
    CHECK(f.state == ST_FAULT && l == 0 && r == 0);
    fsm_step(&f, &ok, 40, &l, &r);
    CHECK(f.state == ST_IDLE && l == 0); /* waits for comms to send ALARM_START again */
    fsm_step(&f, &lifted, 60, &l, &r);
    CHECK(f.state == ST_IDLE); /* picking up an idle bot is not a catch */
    fsm_start(&f, 60);
    fsm_step(&f, &lifted, 80, &l, &r);
    CHECK(f.state == ST_CAUGHT && l == 0 && r == 0);
    fsm_in_t flags = {.edge_r = 1, .obstacle_l = 1, .lifted = 1};
    CHECK(fsm_flags(&flags) == (FL_EDGE | FL_OBSTACLE | FL_LIFTED));
    fsm_in_t right_only = {.obstacle_r = 1};
    CHECK(fsm_flags(&right_only) == FL_OBSTACLE);
}

static int lifted_after(const int16_t a[3], int n)
{
    lift_t l = {0};
    int r = 0;
    for (int i = 0; i < n; i++)
        r = lift_update(&l, a);
    return r;
}

static void lift_detection(void)
{
    const int16_t flat[3] = {0, 0, 16393}, tilted[3] = {0, 12000, 11000}, dropped[3] = {0, 0, 3000},
                  jolt[3] = {0, 0, 26000}, nudge[3] = {2000, 1000, 16200};
    CHECK(!lifted_after(flat, 200));
    CHECK(!lifted_after(nudge, 200)); /* driving bumps are not a pick-up */
    CHECK(!lifted_after(tilted, 9));
    CHECK(lifted_after(tilted, 10)); /* 10 samples = 200 ms */
    CHECK(lifted_after(dropped, 10));
    CHECK(lifted_after(jolt, 10));
    lift_t l = {0};
    for (int i = 0; i < 9; i++)
        lift_update(&l, tilted);
    lift_update(&l, flat); /* one good sample resets the count */
    CHECK(!lift_update(&l, tilted));
}

static uint8_t sent[16][PROTO_MAX_PAYLOAD + 2];
static int nsent;
static void capture(uint8_t type, const uint8_t *p, uint8_t len)
{
    if (nsent < 16) {
        sent[nsent][0] = type;
        sent[nsent][1] = len;
        memcpy(sent[nsent] + 2, p, len);
        nsent++;
    }
}

static void ctl_messages(void)
{
    ctl_t c;
    ctl_sense_t s = {.dist_cm = {SONAR_NONE, SONAR_NONE}, .acc = {0, 0, 16393}, .batt_mv = 6000};
    int8_t l, r;
    ctl_init(&c, capture);
    nsent = 0;
    ctl_tick(&c, &s, 0, &l, &r);
    CHECK(nsent == 1 && sent[0][0] == MSG_STATE && sent[0][1] == 4);
    CHECK(sent[0][2] == ST_IDLE && sent[0][3] == 0 && (sent[0][4] | sent[0][5] << 8) == 6000);
    nsent = 0;
    ctl_tick(&c, &s, 100, &l, &r);
    CHECK(nsent == 0); /* nothing changed, not yet 500 ms */
    ctl_tick(&c, &s, 500, &l, &r);
    CHECK(nsent == 1); /* periodic report */

    proto_msg_t hb = {.type = MSG_HEARTBEAT};
    nsent = 0;
    ctl_rx(&c, &hb, 600);
    CHECK(nsent == 1 && sent[0][0] == MSG_HEARTBEAT); /* echoes heartbeats */

    proto_msg_t start = {.type = MSG_ALARM_START, .len = 1, .payload = {80}};
    ctl_rx(&c, &start, 620);
    nsent = 0;
    ctl_tick(&c, &s, 640, &l, &r);
    CHECK(c.fsm.state == ST_FLEEING && l == 80 && nsent == 1 && sent[0][2] == ST_FLEEING); /* state change reported at once */

    s.edge_l = 1;
    nsent = 0;
    ctl_tick(&c, &s, 660, &l, &r);
    CHECK(nsent == 1 && (sent[0][3] & FL_EDGE)); /* flag change reported at once */
    s.edge_l = 0;

    proto_msg_t stop = {.type = MSG_ALARM_STOP};
    ctl_rx(&c, &stop, 700);
    ctl_tick(&c, &s, 720, &l, &r);
    CHECK(c.fsm.state == ST_IDLE && l == 0);

    /* no heartbeat for LINK_TIMEOUT_MS while fleeing: fault */
    ctl_rx(&c, &start, 800);
    ctl_tick(&c, &s, 800 + LINK_TIMEOUT_MS + 1, &l, &r);
    CHECK(c.fsm.state == ST_FAULT && l == 0);
}

/* Two sonars: only the closer side counts as the obstacle, so the bot turns away from it. */
static void ctl_sonar_sides(void)
{
    ctl_t c;
    int8_t l, r;
    struct {
        uint16_t dl, dr;
        int turn; /* +1 right, -1 left, 0 no obstacle */
    } cases[] = {
        {SONAR_NONE, SONAR_NONE, 0},
        {OBSTACLE_CM, OBSTACLE_CM, 0}, /* at the limit is not too close */
        {12, SONAR_NONE, 1},
        {SONAR_NONE, 12, -1},
        {10, 15, 1},
        {15, 10, -1},
        {10, 10, 1}, /* a tie turns right */
        {5, 300, 1},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        ctl_init(&c, capture);
        proto_msg_t start = {.type = MSG_ALARM_START, .len = 1, .payload = {60}};
        ctl_rx(&c, &start, 0);
        ctl_sense_t s = {.dist_cm = {cases[i].dl, cases[i].dr}, .acc = {0, 0, 16393}};
        uint32_t t = 20;
        nsent = 0;
        ctl_tick(&c, &s, t, &l, &r);
        CHECK(!!(sent[nsent - 1][3] & FL_OBSTACLE) == (cases[i].turn != 0));
        if (!cases[i].turn) {
            CHECK(l == 60 && r == 60);
            continue;
        }
        CHECK(l == -60 && r == -60);
        s.dist_cm[0] = s.dist_cm[1] = SONAR_NONE;
        for (t += 20; t <= 440; t += 20) {
            ctl_rx(&c, &(proto_msg_t){.type = MSG_HEARTBEAT}, t);
            ctl_tick(&c, &s, t, &l, &r);
        }
        CHECK(l == cases[i].turn * 60 && r == -cases[i].turn * 60);
    }
}

static void ctl_battery_flag(void)
{
    ctl_t c;
    ctl_sense_t s = {.dist_cm = {SONAR_NONE, SONAR_NONE}, .acc = {0, 0, 16393}};
    int8_t l, r;
    uint32_t t = 0;
    ctl_init(&c, capture);
    uint16_t levels[] = {6000, BATT_LOW_MV - 1, BATT_LOW_MV + BATT_HYST_MV - 1, BATT_LOW_MV + BATT_HYST_MV + 1, BATT_LOW_MV - 100, 0};
    int want_low[] = {0, 1, 1, 0, 1, 0}; /* hysteresis; 0 mV means not measured */
    for (int i = 0; i < 6; i++) {
        s.batt_mv = levels[i];
        nsent = 0;
        ctl_tick(&c, &s, t += 600, &l, &r);
        CHECK(nsent >= 1 && !!(sent[nsent - 1][3] & FL_LOW_BATT) == want_low[i]);
    }
}

int main(void)
{
    RUN(fsm_start_and_speed);
    RUN(fsm_avoids_edges_and_obstacles);
    RUN(fsm_fault_and_caught);
    RUN(lift_detection);
    RUN(ctl_messages);
    RUN(ctl_sonar_sides);
    RUN(ctl_battery_flag);
    return check_done("control");
}
