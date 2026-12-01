#include <stdio.h>
#include <string.h>
#include "cmd.h"

static int is(const char *line, const char *word)
{
    size_t n = strlen(word);
    return !strncmp(line, word, n) && !line[n + strspn(line + n, " \r")];
}

/* "SMTWTFS" style, Sunday first: '-' is off, any other character on. */
static int parse_days(const char *s, uint8_t *days)
{
    s += strspn(s, " ");
    size_t n = strcspn(s, " \r");
    if (n == 0) {
        *days = SCHED_EVERY_DAY;
        return 0;
    }
    if (n != 7 || s[n + strspn(s + n, " \r")])
        return -1;
    *days = 0;
    for (int i = 0; i < 7; i++)
        if (s[i] != '-')
            *days |= 1 << i;
    return *days ? 0 : -1; /* no days at all is "off", not an alarm */
}

/* "word N" with lo <= N <= hi and nothing after it. */
static int number(const char *line, const char *word, unsigned lo, unsigned hi, unsigned *v)
{
    size_t n = strlen(word);
    int end = 0;
    if (strncmp(line, word, n) || line[n] != ' ' || sscanf(line + n, "%u%n", v, &end) != 1)
        return 0;
    const char *rest = line + n + end;
    return *v >= lo && *v <= hi && !rest[strspn(rest, " \r")];
}

int cmd_run(app_t *a, const char *line, uint32_t now)
{
    unsigned h, m, v;
    int end = 0;
    uint8_t days;
    if (sscanf(line, "set %u:%2u%n", &h, &m, &end) == 2 && h < 24 && m < 60 && !parse_days(line + end, &days)) {
        app_set_alarm(a, (uint16_t)(h * 60 + m), days, 1);
        a->io.say("alarm set");
    } else if (is(line, "off")) {
        app_set_alarm(a, a->sched.minute, a->sched.days, 0);
        a->io.say("alarm off");
    } else if (is(line, "stop")) {
        app_stop(a);
    } else if (is(line, "ring")) {
        app_ring(a, now);
    } else if (is(line, "snooze")) {
        if (app_snooze(a, now))
            a->io.say("not ringing");
    } else if (number(line, "speed", 10, 100, &v)) {
        a->speed = (uint8_t)v;
    } else if (number(line, "snoozemin", 1, 30, &v)) {
        a->snooze_min = (uint8_t)v;
    } else {
        return -1;
    }
    return 0;
}
