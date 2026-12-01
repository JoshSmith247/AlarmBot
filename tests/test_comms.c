/* Comms board logic: time zones, schedule, commands, alarm behaviour, OLED screen, eyes.
 * Run with -v to print the OLED screens and eye frames as text art. */
#include <string.h>
#include "check.h"
#include "cmd.h"
#include "eyes.h"
#include "messages.h"
#include "tz.h"
#include "view.h"

/* 2026-12-01, a Tuesday, at local midnight */
#define TUE 1796083200u
#define DAY 86400u
#define AT(day, h, m) ((day) + (h) * 3600u + (m) * 60u)

static int verbose;

/* ---- fake board ---- */
static char said[2048];
static uint8_t last_type, last_payload[4], buzzer, face;
static void io_send(uint8_t t, const uint8_t *p, uint8_t l)
{
    last_type = t;
    if (l)
        memcpy(last_payload, p, l < 4 ? l : 4);
}
static void io_buzzer(int on) { buzzer = (uint8_t)on; }
static void io_face(uint8_t f) { face = f; }
static void io_say(const char *m)
{
    strcat(said, m);
    strcat(said, ";");
}
static const app_io_t io = {io_send, io_buzzer, io_face, io_say};

static void fresh(app_t *a)
{
    said[0] = 0;
    app_init(a, &io);
}

/* fires of sched_due over local seconds a..b, one call per second */
static int fires(sched_t *s, uint32_t a, uint32_t b)
{
    int n = 0;
    for (uint32_t t = a; t <= b; t++)
        n += sched_due(s, t);
    return n;
}

/* ---- time zones ---- */
static void tz_rules(void)
{
    const int32_t cst = -6 * 3600, cet = 3600;
    /* US 2026: 8 Mar 08:00 UTC to 1 Nov 07:00 UTC */
    CHECK(tz_offset(1772956799, cst, TZ_DST_US) == cst);
    CHECK(tz_offset(1772956800, cst, TZ_DST_US) == cst + 3600);
    CHECK(tz_offset(1793516399, cst, TZ_DST_US) == cst + 3600);
    CHECK(tz_offset(1793516400, cst, TZ_DST_US) == cst);
    /* US 2027 starts 14 Mar */
    CHECK(tz_offset(1805011199, cst, TZ_DST_US) == cst);
    CHECK(tz_offset(1805011200, cst, TZ_DST_US) == cst + 3600);
    /* US Eastern: same local times, different UTC instants */
    CHECK(tz_offset(1772953199, -5 * 3600, TZ_DST_US) == -5 * 3600);
    CHECK(tz_offset(1772953200, -5 * 3600, TZ_DST_US) == -4 * 3600);
    /* EU 2026: 29 Mar to 25 Oct, 01:00 UTC, whatever the zone */
    CHECK(tz_offset(1774745999, cet, TZ_DST_EU) == cet);
    CHECK(tz_offset(1774746000, cet, TZ_DST_EU) == cet + 3600);
    CHECK(tz_offset(1792889999, cet, TZ_DST_EU) == cet + 3600);
    CHECK(tz_offset(1792890000, cet, TZ_DST_EU) == cet);
    CHECK(tz_offset(1774746000, 0, TZ_DST_EU) == 3600); /* UK */
    /* no DST, and year boundaries */
    CHECK(tz_offset(1780000000, cst, TZ_DST_NONE) == cst);
    CHECK(tz_offset(1798761600, cst, TZ_DST_US) == cst); /* 1 Jan 2027 UTC */
}

/* ---- schedule ---- */
static void sched_basic(void)
{
    sched_t s = {.minute = 7 * 60 + 30, .enabled = 1, .days = SCHED_EVERY_DAY};
    CHECK(sched_weekday(TUE) == 2);
    CHECK(fires(&s, AT(TUE, 7, 0), AT(TUE, 8, 0)) == 1);
    CHECK(fires(&s, AT(TUE, 8, 0), AT(TUE, 9, 0)) == 0);
    CHECK(fires(&s, AT(TUE + DAY, 7, 29), AT(TUE + DAY, 7, 31)) == 1); /* again the next day */
    s.enabled = 0;
    CHECK(fires(&s, AT(TUE + 2 * DAY, 7, 0), AT(TUE + 2 * DAY, 8, 0)) == 0);
    /* midnight alarm */
    s = (sched_t){.minute = 0, .enabled = 1, .days = SCHED_EVERY_DAY};
    CHECK(fires(&s, TUE - 60, TUE + 60) == 1);
}

static void sched_clock_edge_cases(void)
{
    sched_t s = {.minute = 7 * 60 + 30, .enabled = 1, .days = SCHED_EVERY_DAY};
    /* booting at exactly the alarm minute does not fire: there is no earlier time to cross from */
    CHECK(sched_due(&s, AT(TUE, 7, 30)) == 0);
    /* clock unset, then first sync after the alarm time */
    s = (sched_t){.minute = 90, .enabled = 1, .days = SCHED_EVERY_DAY};
    sched_due(&s, 0);
    CHECK(fires(&s, AT(TUE, 1, 40), AT(TUE, 1, 45)) == 0);
    /* a jump of more than two hours across the alarm does not fire */
    s = (sched_t){.minute = 7 * 60, .enabled = 1, .days = SCHED_EVERY_DAY};
    sched_due(&s, AT(TUE, 4, 0));
    CHECK(sched_due(&s, AT(TUE, 7, 30)) == 0);
    /* spring forward 01:59:59 -> 03:00:00 still fires a 02:30 alarm */
    s = (sched_t){.minute = 150, .enabled = 1, .days = SCHED_EVERY_DAY};
    CHECK(fires(&s, AT(TUE, 1, 0), AT(TUE, 2, 0) - 1) + fires(&s, AT(TUE, 3, 0), AT(TUE, 3, 5)) == 1);
    /* fall back: 01:00-02:00 twice, a 01:30 alarm fires once */
    s = (sched_t){.minute = 90, .enabled = 1, .days = SCHED_EVERY_DAY};
    CHECK(fires(&s, AT(TUE, 0, 50), AT(TUE, 2, 0) - 1) + fires(&s, AT(TUE, 1, 0), AT(TUE, 2, 5)) == 1);
}

static void sched_weekdays(void)
{
    sched_t s = {.minute = 7 * 60 + 30, .enabled = 1, .days = 0x3E}; /* Mon-Fri */
    uint32_t sat = TUE + 4 * DAY, sun = TUE + 5 * DAY, mon = TUE + 6 * DAY;
    CHECK(sched_weekday(sat) == 6 && sched_weekday(sun) == 0 && sched_weekday(mon) == 1);
    CHECK(fires(&s, AT(TUE, 7, 0), AT(TUE, 8, 0)) == 1);
    CHECK(fires(&s, AT(sat, 7, 0), AT(sat, 8, 0)) == 0);
    CHECK(fires(&s, AT(sun, 7, 0), AT(sun, 8, 0)) == 0);
    CHECK(fires(&s, AT(mon, 7, 0), AT(mon, 8, 0)) == 1);
    /* next alarm */
    CHECK(sched_next(&s, AT(TUE, 6, 0)) == AT(TUE, 7, 30));
    CHECK(sched_next(&s, AT(TUE, 7, 30)) == AT(TUE + DAY, 7, 30));
    CHECK(sched_next(&s, AT(sat, 9, 0)) == AT(mon, 7, 30));
    s.days = 1 << 2; /* Tuesdays only: a week ahead */
    CHECK(sched_next(&s, AT(TUE, 8, 0)) == AT(TUE + 7 * DAY, 7, 30));
    s.enabled = 0;
    CHECK(sched_next(&s, AT(TUE, 6, 0)) == 0);
    s.enabled = 1;
    CHECK(sched_next(&s, 0) == 0); /* clock not set */
}

/* ---- commands ---- */
static void commands(void)
{
    app_t a;
    fresh(&a);
    CHECK(cmd_run(&a, "set 07:30", 0) == 0 && a.sched.minute == 450 && a.sched.days == SCHED_EVERY_DAY && a.sched.enabled);
    CHECK(cmd_run(&a, "set 6:05 -MTWTF-", 0) == 0 && a.sched.minute == 365 && a.sched.days == 0x3E);
    CHECK(cmd_run(&a, "set 6:05 s-----s\r", 0) == 0 && a.sched.days == 0x41);
    CHECK(cmd_run(&a, "off", 0) == 0 && !a.sched.enabled && a.sched.minute == 365 && a.sched.days == 0x41);
    CHECK(cmd_run(&a, "speed 80", 0) == 0 && a.speed == 80);
    CHECK(cmd_run(&a, "snoozemin 5", 0) == 0 && a.snooze_min == 5);
    CHECK(cmd_run(&a, "ring", 0) == 0 && a.ringing);
    CHECK(cmd_run(&a, "snooze", 0) == 0 && a.snoozing);
    CHECK(cmd_run(&a, "stop", 0) == 0 && !a.snoozing);
    CHECK(strstr(said, "alarm set;") && strstr(said, "alarm off;"));

    const char *bad[] = {"", "nonsense", "set", "set 24:00", "set 07:60", "set 07:300", "set 07:30 SMTWTF", "set 07:30 SMTWTFSS",
                         "set 07:30 -------", "set 07:30 SMTWTFS x", "ring now", "speed", "speed 5", "speed 101", "speed 80x",
                         "snoozemin 0", "snoozemin 31", "offf"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        app_t b;
        fresh(&b);
        int r = cmd_run(&b, bad[i], 0);
        CHECK(r == -1);
        if (r != -1)
            printf("    accepted: \"%s\"\n", bad[i]);
        CHECK(b.speed == DEFAULT_SPEED && b.snooze_min == DEFAULT_SNOOZE_MIN && !b.ringing && !b.sched.enabled);
    }
}

/* ---- alarm behaviour ---- */
static void ringing(void)
{
    app_t a;
    fresh(&a);
    cmd_run(&a, "speed 70", 0);
    app_ring(&a, 1000);
    CHECK(a.ringing && buzzer && face == FACE_ANGRY && last_type == MSG_ALARM_START && last_payload[0] == 70);
    app_tick(&a, 0, 1000 + BEEP_MS);
    CHECK(!buzzer); /* beeps */
    app_tick(&a, 0, 1000 + 2 * BEEP_MS);
    CHECK(buzzer);
    /* repeats ALARM_START until the bot reports fleeing */
    last_type = 0;
    app_tick(&a, 0, 1000 + HEARTBEAT_MS);
    CHECK(last_type == MSG_ALARM_START || last_type == MSG_HEARTBEAT);
    proto_msg_t fleeing = {.type = MSG_STATE, .len = 4, .payload = {ST_FLEEING, 0, 0, 0}};
    app_rx(&a, &fleeing, 2100);
    last_type = 0;
    app_tick(&a, 0, 2100 + 2 * HEARTBEAT_MS);
    CHECK(last_type != MSG_ALARM_START);
    /* gives up after RING_MAX_MS */
    app_tick(&a, 0, 1000 + RING_MAX_MS);
    CHECK(!a.ringing && !buzzer && last_type == MSG_ALARM_STOP && strstr(said, "timeout;"));
}

static void alarm_fires_from_schedule(void)
{
    app_t a;
    fresh(&a);
    cmd_run(&a, "set 07:30 -MTWTF-", 0);
    uint32_t now = 0;
    for (uint32_t t = AT(TUE, 7, 29); t <= AT(TUE, 7, 31) && !a.ringing; t++, now += 1000)
        app_tick(&a, t, now);
    CHECK(a.ringing);
    /* changing the alarm later the same day still fires the new time */
    app_stop(&a);
    cmd_run(&a, "set 09:00 -MTWTF-", now);
    for (uint32_t t = AT(TUE, 8, 59); t <= AT(TUE, 9, 1) && !a.ringing; t++, now += 1000)
        app_tick(&a, t, now);
    CHECK(a.ringing);
    /* the boot resend of the same alarm does not make it fire twice */
    app_stop(&a);
    cmd_run(&a, "set 09:00 -MTWTF-", now);
    int rang = 0;
    for (uint32_t t = AT(TUE, 9, 1); t <= AT(TUE, 9, 3); t++, now += 1000) {
        app_tick(&a, t, now);
        rang |= a.ringing;
    }
    CHECK(!rang);
}

static void snooze(void)
{
    app_t a;
    fresh(&a);
    cmd_run(&a, "snoozemin 5", 0);
    CHECK(app_snooze(&a, 0) == -1); /* nothing to snooze */
    app_ring(&a, 1000);
    CHECK(app_snooze(&a, 2000) == 0);
    CHECK(!a.ringing && a.snoozing && !buzzer && last_type == MSG_ALARM_STOP && face == FACE_SLEEPY && strstr(said, "snoozed;"));
    app_tick(&a, 0, 2000 + 5 * 60000 - 1);
    CHECK(!a.ringing);
    app_tick(&a, 0, 2000 + 5 * 60000);
    CHECK(a.ringing && !a.snoozing && face == FACE_ANGRY);
    /* stop during a snooze cancels it */
    app_snooze(&a, 400000);
    app_stop(&a);
    app_tick(&a, 0, 400000 + 6 * 60000);
    CHECK(!a.ringing && !a.snoozing && face == FACE_AWAKE);
    /* the scheduled alarm during a snooze just rings */
    cmd_run(&a, "set 07:30", 0);
    app_ring(&a, 500000);
    app_snooze(&a, 500000);
    app_tick(&a, AT(TUE, 7, 29) + 59, 500100);
    app_tick(&a, AT(TUE, 7, 30), 501000);
    CHECK(a.ringing && !a.snoozing);
}

static void caught(void)
{
    app_t a;
    fresh(&a);
    app_ring(&a, 0);
    proto_msg_t m = {.type = MSG_STATE, .len = 4, .payload = {ST_CAUGHT, FL_LIFTED, 0, 0}};
    app_rx(&a, &m, 500);
    CHECK(!a.ringing && !buzzer && last_type == MSG_ALARM_STOP && face == FACE_HAPPY && strstr(said, "caught;"));
    /* happy for HAPPY_MS, even though the bot is idle again straight away */
    m.payload[0] = ST_IDLE;
    app_rx(&a, &m, 520);
    app_tick(&a, 0, 500 + HAPPY_MS - 1);
    CHECK(face == FACE_HAPPY);
    app_tick(&a, 0, 500 + HAPPY_MS);
    CHECK(face == FACE_AWAKE);
    /* caught while not ringing is ignored */
    said[0] = 0;
    m.payload[0] = ST_CAUGHT;
    app_rx(&a, &m, 900);
    CHECK(!strstr(said, "caught"));
}

static void bot_status_and_battery(void)
{
    app_t a;
    fresh(&a);
    proto_msg_t m = {.type = MSG_STATE, .len = 4, .payload = {ST_IDLE, FL_LOW_BATT | FL_EDGE, 0x88, 0x11}};
    app_rx(&a, &m, 0);
    app_rx(&a, &m, 500);
    CHECK(a.batt_mv == 0x1188 && !strcmp(said, "battery low;")); /* reported once */
    m.payload[1] = 0;
    app_rx(&a, &m, 1000);
    CHECK(app_take_flags(&a) == (FL_LOW_BATT | FL_EDGE)); /* seen since last time */
    CHECK(app_take_flags(&a) == 0);
    m.payload[1] = FL_LOW_BATT;
    app_rx(&a, &m, 1500);
    CHECK(!strcmp(said, "battery low;battery low;")); /* reported again after recovering */
    proto_msg_t old = {.type = MSG_STATE, .len = 2, .payload = {ST_IDLE, 0}};
    app_rx(&a, &old, 2000);
    CHECK(a.batt_mv == 0x1188); /* the 2-byte form keeps the last reading */
    proto_msg_t runt = {.type = MSG_STATE, .len = 1, .payload = {ST_CAUGHT}};
    app_rx(&a, &runt, 2500);
    CHECK(a.ctl_state == ST_IDLE); /* too short, ignored */
}

static void link_reporting(void)
{
    app_t a;
    proto_msg_t hb = {.type = MSG_HEARTBEAT};
    fresh(&a);
    app_tick(&a, 0, 100);
    CHECK(said[0] == 0); /* too early to judge */
    app_tick(&a, 0, LINK_TIMEOUT_MS);
    CHECK(!strcmp(said, "motion board lost;"));
    app_tick(&a, 0, LINK_TIMEOUT_MS + 500);
    CHECK(!strcmp(said, "motion board lost;"));
    app_rx(&a, &hb, 5000);
    app_tick(&a, 0, 5001);
    CHECK(!strcmp(said, "motion board lost;motion board ok;") && a.link_report == LINK_UP);
    app_tick(&a, 0, 5000 + LINK_TIMEOUT_MS + 1);
    CHECK(!strcmp(said, "motion board lost;motion board ok;motion board lost;"));
    fresh(&a);
    app_rx(&a, &hb, 50);
    app_tick(&a, 0, 60);
    CHECK(!strcmp(said, "motion board ok;"));
}

/* ---- OLED screen ---- */
static uint8_t fb[VIEW_BYTES];

static void show(const char *title)
{
    if (!verbose)
        return;
    printf("\n  %s\n", title);
    for (int y = 0; y < VIEW_H; y++) {
        if (y == 16)
            printf("     ---- yellow above, blue below ----\n");
        printf("  %2d ", y);
        for (int x = 0; x < VIEW_W; x++)
            putchar(fb[(y / 8) * VIEW_W + x] >> (y % 8) & 1 ? '#' : '.');
        putchar('\n');
    }
}

static int lit(const uint8_t *f, int x, int y)
{
    return f[(y / 8) * VIEW_W + x] >> (y % 8) & 1;
}

/* Does fb show exactly text s (and nothing else) in its box at x,y? x < 0 means centred. */
static int shows(const char *s, int x, int y, int scale)
{
    static uint8_t want[VIEW_BYTES];
    int w = (int)strlen(s) * 6 * scale - scale;
    if (x < 0)
        x = (VIEW_W - w) / 2;
    memset(want, 0, sizeof want);
    view_text(want, x, y, s, scale);
    for (int yy = y; yy < y + 8 * scale && yy < VIEW_H; yy++)
        for (int xx = x; xx < x + w && xx < VIEW_W; xx++)
            if (lit(fb, xx, yy) != lit(want, xx, yy))
                return 0;
    return 1;
}

static int right_aligned(const char *s)
{
    return shows(s, VIEW_W - ((int)strlen(s) * 6 - 1), 8, 1);
}

static void screens(void)
{
    app_t a;
    fresh(&a);
    cmd_run(&a, "set 07:30 -MTWTF-", 0);
    a.batt_mv = 5640;
    a.link_report = LINK_UP;

    view_draw(fb, &a, AT(TUE, 6, 12), 0, 1);
    show("Tue 06:12, weekday alarm");
    CHECK(shows("ALARM 07:30 -MTWTF-", 0, 0, 1));
    CHECK(shows("BAT 5.6V", 0, 8, 1));
    CHECK(right_aligned("WIFI"));
    CHECK(shows("06:12", -1, 20, 4));
    CHECK(shows("NEXT TUE 07:30", -1, 56, 1));
    for (int x = 0; x < VIEW_W; x++)
        CHECK(!lit(fb, x, 15) && !lit(fb, x, 16)); /* nothing straddles the yellow/blue line */

    view_draw(fb, &a, AT(TUE, 8, 0), 0, 1);
    CHECK(shows("NEXT WED 07:30", -1, 56, 1));
    view_draw(fb, &a, AT(TUE + 3 * DAY, 8, 0), 0, 1); /* Friday after the alarm */
    CHECK(shows("NEXT MON 07:30", -1, 56, 1));

    a.ringing = 1;
    a.link_report = LINK_DOWN;
    a.ctl_flags = FL_LOW_BATT;
    a.batt_mv = 4450;
    view_draw(fb, &a, AT(TUE, 7, 30), 0, 1);
    show("ringing, motion board lost, low battery");
    CHECK(shows("WAKE UP!", -1, 56, 1));
    CHECK(right_aligned("NO BOT"));
    CHECK(shows("BAT 4.4V LOW", 0, 8, 1));

    a.ringing = 0;
    a.snoozing = 1;
    a.snooze_until = 9 * 60000;
    view_draw(fb, &a, AT(TUE, 7, 31), 0, 1);
    show("snoozing");
    CHECK(shows("SNOOZE UNTIL 07:40", -1, 56, 1));

    a.snoozing = 0;
    a.batt_mv = 0;
    cmd_run(&a, "set 6:00", 0);
    view_draw(fb, &a, 0, 0, 0);
    show("clock not set, no Wi-Fi, every-day alarm");
    CHECK(shows("ALARM 06:00", 0, 0, 1));
    CHECK(shows("BAT --", 0, 8, 1));
    CHECK(right_aligned("NO WIFI"));
    CHECK(shows("--:--", -1, 20, 4));
    CHECK(shows("WAITING FOR TIME", -1, 56, 1));

    cmd_run(&a, "off", 0);
    view_draw(fb, &a, AT(TUE, 23, 59), 0, 1);
    CHECK(shows("ALARM OFF", 0, 0, 1));
    CHECK(shows("23:59", -1, 20, 4));
    CHECK(shows("NO ALARM SET", -1, 56, 1));

    /* text stays on screen: the longest lines fit in 128 px */
    CHECK((int)strlen("ALARM 07:30 -MTWTF-") * 6 - 1 <= VIEW_W);
    CHECK((int)strlen("SNOOZE UNTIL 07:40") * 6 - 1 <= VIEW_W);
    CHECK((int)strlen("BAT 4.4V LOW") * 6 + 1 + (int)strlen("NO WIFI") * 6 - 1 <= VIEW_W);
}

/* ---- eyes ---- */
static void show_eyes(const char *title, uint8_t f, uint32_t now)
{
    if (!verbose)
        return;
    uint32_t l[EYE_PIXELS], r[EYE_PIXELS];
    eyes_render(f, now, 0, 0, 8, l);
    eyes_render(f, now, 1, 0, 8, r);
    printf("\n  %s (left, right as seen)\n", title);
    for (int row = 0; row < 8; row++) {
        printf("  ");
        for (int c = 0; c < 8; c++)
            putchar(l[row * 8 + c] ? '#' : '.');
        printf("   ");
        for (int c = 0; c < 8; c++)
            putchar(r[row * 8 + c] ? '#' : '.');
        putchar('\n');
    }
}

static void eyes(void)
{
    uint32_t l[EYE_PIXELS], r[EYE_PIXELS], s[EYE_PIXELS], rot[EYE_PIXELS];
    for (uint8_t f = FACE_AWAKE; f <= FACE_SLEEPY; f++) {
        eyes_render(f, 1000, 0, 0, 8, l);
        eyes_render(f, 1000, 1, 0, 8, r);
        int on = 0, mirrored = 1, capped = 1;
        for (int row = 0; row < 8; row++)
            for (int c = 0; c < 8; c++) {
                uint32_t p = l[row * 8 + c];
                on += p != 0;
                mirrored &= !p == !r[row * 8 + 7 - c];
                capped &= (p >> 16 & 0xFF) <= 8 && (p >> 8 & 0xFF) <= 8 && (p & 0xFF) <= 8;
            }
        CHECK(on > 0 && mirrored && capped);
        /* serpentine wiring reverses odd rows; rotation flips the whole panel */
        eyes_render(f, 1000, 0, EYES_SERP, 8, s);
        eyes_render(f, 1000, 0, EYES_ROT180, 8, rot);
        int serp_ok = 1, rot_ok = 1;
        for (int i = 0; i < EYE_PIXELS; i++) {
            int row = i / 8, c = i % 8;
            serp_ok &= s[row * 8 + (row & 1 ? 7 - c : c)] == l[i];
            rot_ok &= rot[63 - i] == l[i];
        }
        CHECK(serp_ok && rot_ok);
    }
    show_eyes("awake", FACE_AWAKE, 1000);
    show_eyes("awake, blinking", FACE_AWAKE, 4050);
    show_eyes("angry", FACE_ANGRY, 0);
    show_eyes("happy", FACE_HAPPY, 0);
    show_eyes("sleepy", FACE_SLEEPY, 0);

    /* colours, as GRB words */
    eyes_render(FACE_ANGRY, 0, 0, 0, 8, l);
    CHECK(l[0] == 8u << 8); /* bright red, top-left pixel of the angry left eye */
    eyes_render(FACE_ANGRY, BEEP_MS, 0, 0, 8, l);
    CHECK(l[0] == 2u << 8); /* dim red on the off beat */
    eyes_render(FACE_HAPPY, 0, 0, 0, 8, l);
    CHECK(l[2 * 8 + 2] == (8u << 16 | 2u)); /* green */
    /* frame ids change exactly when the picture does */
    CHECK(eyes_render(FACE_AWAKE, 1000, 0, 0, 8, l) == eyes_render(FACE_AWAKE, 2000, 0, 0, 8, l));
    CHECK(eyes_render(FACE_AWAKE, 1000, 0, 0, 8, l) != eyes_render(FACE_AWAKE, 4050, 0, 0, 8, l));
    CHECK(eyes_render(FACE_ANGRY, 0, 0, 0, 8, l) != eyes_render(FACE_ANGRY, BEEP_MS, 0, 0, 8, l));
    CHECK(eyes_render(FACE_HAPPY, 0, 0, 0, 8, l) != eyes_render(FACE_SLEEPY, 0, 0, 0, 8, l));
}

int main(int argc, char **argv)
{
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    RUN(tz_rules);
    RUN(sched_basic);
    RUN(sched_clock_edge_cases);
    RUN(sched_weekdays);
    RUN(commands);
    RUN(ringing);
    RUN(alarm_fires_from_schedule);
    RUN(snooze);
    RUN(caught);
    RUN(bot_status_and_battery);
    RUN(link_reporting);
    RUN(screens);
    RUN(eyes);
    return check_done("comms");
}
