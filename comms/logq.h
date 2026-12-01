#pragma once

/* Log lines from network callbacks (SNTP, TCP, DNS), which run in the background
 * interrupt. Printing there can deadlock against a printf in the main loop holding the
 * stdio lock, so they queue here and the main loop prints them. logq must be called
 * with the lwIP lock held (true in callbacks, or inside cyw43_arch_lwip_begin/end). */
void logq(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* Main loop only: prints and clears the queue. */
void logq_flush(void);
