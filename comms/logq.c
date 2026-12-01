#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/cyw43_arch.h"
#include "logq.h"

static char q[512];
static size_t q_len;

void logq(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(q + q_len, sizeof q - q_len, fmt, ap);
    va_end(ap);
    if (n > 0 && q_len + (size_t)n < sizeof q)
        q_len += (size_t)n;
    else
        q[q_len] = 0; /* full: drop the line */
}

void logq_flush(void)
{
    static char out[sizeof q];
    cyw43_arch_lwip_begin();
    memcpy(out, q, q_len);
    out[q_len] = 0;
    q_len = 0;
    cyw43_arch_lwip_end();
    if (out[0])
        fputs(out, stdout);
}
