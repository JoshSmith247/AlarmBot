#pragma once
#include "app.h"

/* set HH:MM [SMTWTFS] | off | stop | ring | snooze | speed 10-100 | snoozemin 1-30.
 * Days are Sunday first, '-' for off ("-MTWTF-" is weekdays); left out means every day.
 * Returns 0 when handled, -1 otherwise. */
int cmd_run(app_t *a, const char *line, uint32_t now);
