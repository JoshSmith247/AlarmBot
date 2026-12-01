#pragma once
#include "link.h"
#include "protocol.h"
#include "sched.h"

enum { FACE_AWAKE, FACE_ANGRY, FACE_HAPPY, FACE_SLEEPY };
enum { LINK_UNKNOWN, LINK_UP, LINK_DOWN };

typedef struct {
    void (*send)(uint8_t type, const uint8_t *payload, uint8_t len);
    void (*buzzer)(int on);
    void (*face)(uint8_t face);
    void (*say)(const char *msg);
} app_io_t;

typedef struct {
    app_io_t io;
    sched_t sched;
    link_t link;
    uint8_t ringing, snoozing, ctl_state, ctl_flags, flags_seen, face, beep, link_report;
    uint8_t speed, snooze_min; /* settings, kept in flash with the alarm */
    uint16_t batt_mv;
    uint32_t next_hb, next_start, ring_start, next_beep, snooze_until, happy_until;
} app_t;

void app_init(app_t *a, const app_io_t *io);
void app_set_alarm(app_t *a, uint16_t minute, uint8_t days, int enabled);
void app_ring(app_t *a, uint32_t now);
void app_stop(app_t *a);
/* Silences a ringing alarm and rings again after snooze_min. Returns -1 if not ringing. */
int app_snooze(app_t *a, uint32_t now);
void app_rx(app_t *a, const proto_msg_t *m, uint32_t now);
void app_tick(app_t *a, uint32_t local_s, uint32_t now);
/* Flags seen since the last call (edge, obstacle, lifted, low battery), then clears them. */
uint8_t app_take_flags(app_t *a);
