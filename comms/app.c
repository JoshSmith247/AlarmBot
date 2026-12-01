#include "app.h"
#include "messages.h"

void app_init(app_t *a, const app_io_t *io)
{
    *a = (app_t){.io = *io, .face = 0xFF, .speed = DEFAULT_SPEED, .snooze_min = DEFAULT_SNOOZE_MIN};
    a->sched.days = SCHED_EVERY_DAY;
    a->io.face(a->face = FACE_AWAKE);
}

static void set_face(app_t *a, uint8_t f)
{
    if (f != a->face)
        a->io.face(a->face = f);
}

void app_set_alarm(app_t *a, uint16_t minute, uint8_t days, int enabled)
{
    if (minute != a->sched.minute || days != a->sched.days)
        a->sched.last_day = 0; /* a new time can still fire today */
    a->sched.minute = minute;
    a->sched.days = days & SCHED_EVERY_DAY;
    a->sched.enabled = enabled;
}

static void start_motion(app_t *a, uint32_t now)
{
    a->io.send(MSG_ALARM_START, &a->speed, 1);
    a->next_start = now + HEARTBEAT_MS;
}

void app_ring(app_t *a, uint32_t now)
{
    a->ringing = 1;
    a->snoozing = 0;
    a->io.buzzer(a->beep = 1);
    a->ring_start = now;
    a->next_beep = now + BEEP_MS;
    set_face(a, FACE_ANGRY);
    start_motion(a, now);
    a->io.say("ringing");
}

static void silence(app_t *a)
{
    a->ringing = 0;
    a->io.buzzer(0);
    a->io.send(MSG_ALARM_STOP, 0, 0);
}

void app_stop(app_t *a)
{
    silence(a);
    a->snoozing = 0;
    set_face(a, FACE_AWAKE);
    a->io.say("stopped");
}

int app_snooze(app_t *a, uint32_t now)
{
    if (!a->ringing)
        return -1;
    silence(a);
    a->snoozing = 1;
    a->snooze_until = now + a->snooze_min * 60000u;
    set_face(a, FACE_SLEEPY);
    a->io.say("snoozed");
    return 0;
}

void app_rx(app_t *a, const proto_msg_t *m, uint32_t now)
{
    link_rx(&a->link, now);
    if (m->type != MSG_STATE || m->len < 2)
        return;
    a->ctl_state = m->payload[0];
    if ((m->payload[1] & FL_LOW_BATT) && !(a->ctl_flags & FL_LOW_BATT))
        a->io.say("battery low");
    a->ctl_flags = m->payload[1];
    a->flags_seen |= m->payload[1];
    if (m->len >= 4)
        a->batt_mv = (uint16_t)(m->payload[2] | m->payload[3] << 8);
    if (a->ctl_state == ST_CAUGHT && (a->ringing || a->snoozing)) {
        a->snoozing = 0;
        silence(a);
        set_face(a, FACE_HAPPY);
        a->happy_until = now + HAPPY_MS;
        a->io.say("caught");
    }
}

uint8_t app_take_flags(app_t *a)
{
    uint8_t f = a->flags_seen | a->ctl_flags;
    a->flags_seen = 0;
    return f;
}

/* Tells the server when the control board starts or stops answering. Before the
 * first heartbeat it waits one timeout after boot before calling the link down. */
static void report_link(app_t *a, uint32_t now)
{
    if (link_alive(&a->link, now)) {
        if (a->link_report != LINK_UP)
            a->io.say("motion board ok");
        a->link_report = LINK_UP;
    } else if (a->link_report != LINK_DOWN && (a->link.seen || now >= LINK_TIMEOUT_MS)) {
        a->io.say("motion board lost");
        a->link_report = LINK_DOWN;
    }
}

void app_tick(app_t *a, uint32_t local_s, uint32_t now)
{
    report_link(a, now);
    if ((int32_t)(now - a->next_hb) >= 0) {
        a->io.send(MSG_HEARTBEAT, 0, 0);
        a->next_hb = now + HEARTBEAT_MS;
    }
    if (sched_due(&a->sched, local_s) && !a->ringing)
        app_ring(a, now);
    if (a->snoozing && (int32_t)(now - a->snooze_until) >= 0)
        app_ring(a, now);
    if (a->ringing && now - a->ring_start >= RING_MAX_MS) {
        app_stop(a);
        a->io.say("timeout");
    }
    if (a->ringing && (int32_t)(now - a->next_beep) >= 0) {
        a->io.buzzer(a->beep ^= 1);
        a->next_beep = now + BEEP_MS;
    }
    if (a->ringing && a->ctl_state != ST_FLEEING && (int32_t)(now - a->next_start) >= 0)
        start_motion(a, now);
    if (!a->ringing && a->face == FACE_HAPPY && (int32_t)(now - a->happy_until) >= 0)
        set_face(a, FACE_AWAKE);
}
