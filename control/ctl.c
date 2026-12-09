#include "ctl.h"
#include "messages.h"

void ctl_init(ctl_t *c, send_fn send)
{
    *c = (ctl_t){.send = send, .last_state = 0xFF};
    fsm_init(&c->fsm);
}

void ctl_rx(ctl_t *c, const proto_msg_t *m, uint32_t now)
{
    link_rx(&c->link, now);
    if (m->type == MSG_HEARTBEAT)
        c->send(MSG_HEARTBEAT, 0, 0);
    else if (m->type == MSG_ALARM_START)
        fsm_start(&c->fsm, m->len ? m->payload[0] : 0);
    else if (m->type == MSG_ALARM_STOP)
        fsm_stop(&c->fsm);
}

void ctl_tick(ctl_t *c, const ctl_sense_t *s, uint32_t now, int8_t *left, int8_t *right)
{
    fsm_in_t in = {
        .edge_l = s->edge_l,
        .edge_r = s->edge_r,
        /* Only the closer side is flagged, so the bot turns away from it; a tie counts as left. */
        .obstacle_l = s->dist_cm[0] < OBSTACLE_CM && s->dist_cm[0] <= s->dist_cm[1],
        .obstacle_r = s->dist_cm[1] < OBSTACLE_CM && s->dist_cm[1] < s->dist_cm[0],
        .lifted = lift_update(&c->lift, s->acc),
        .link_ok = link_alive(&c->link, now),
    };
    fsm_step(&c->fsm, &in, now, left, right);

    if (s->batt_mv && s->batt_mv < BATT_LOW_MV)
        c->batt_low = 1;
    else if (!s->batt_mv || s->batt_mv > BATT_LOW_MV + BATT_HYST_MV)
        c->batt_low = 0;

    uint8_t flags = fsm_flags(&in) | (c->batt_low ? FL_LOW_BATT : 0);
    if (c->fsm.state != c->last_state || flags != c->last_flags || (int32_t)(now - c->next_report) >= 0) {
        uint8_t p[4] = {c->fsm.state, flags, (uint8_t)s->batt_mv, (uint8_t)(s->batt_mv >> 8)};
        c->send(MSG_STATE, p, 4);
        c->last_state = c->fsm.state;
        c->last_flags = flags;
        c->next_report = now + 500;
    }
}
