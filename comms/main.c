#include <stdio.h>
#include <string.h>
#include "hardware/watchdog.h"
#include "lwip/apps/sntp.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#include "app.h"
#include "bus.h"
#include "cloud.h"
#include "cmd.h"
#include "logq.h"
#include "motion.h"
#ifdef WOKWI
#include "config_wokwi.h"
#else
#include "config.h"
#endif
#include "pins.h"
#include "store.h"
#include "tz.h"
#include "ui.h"
#include "view.h"

#ifndef TZ_DST
#define TZ_DST TZ_DST_NONE
#endif

/* The watchdog resets the chip (and so stops the servos) if either core stops: core 0 by not
 * feeding it, core 1 by not ticking for MOTION_STALL_MS. Armed after the Wi-Fi connect, which blocks. */
#define WATCHDOG_MS 3000
#define MOTION_STALL_MS 1000

#define WIFI_AUTH (sizeof WIFI_PASS > 1 ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN)

static uint32_t clock_s, clock_at_ms;

/* Called by SNTP in the background interrupt, with the lwIP lock held. */
void ntp_set(uint32_t sec)
{
    clock_s = sec;
    clock_at_ms = to_ms_since_boot(get_absolute_time());
    uint32_t t = sec + tz_offset(sec, TZ_OFFSET_S, TZ_DST);
    logq("ntp sync, local %02lu:%02lu:%02lu\n", (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60));
}

static uint32_t local_now(uint32_t now)
{
    cyw43_arch_lwip_begin(); /* ntp_set may be updating the pair */
    uint32_t s = clock_s, at = clock_at_ms;
    cyw43_arch_lwip_end();
    if (!s)
        return 0;
    uint32_t utc = s + (now - at) / 1000;
    return utc + tz_offset(utc, TZ_OFFSET_S, TZ_DST);
}

static void say(const char *msg)
{
    cloud_publish(msg);
}

int main(void)
{
    stdio_init_all();
    if (watchdog_enable_caused_reboot())
        printf("restarted by the watchdog\n");
    bus_init();
    ui_init();
    motion_start();
    cloud_init();

    app_t app;
    app_init(&app, &(app_io_t){motion_send, ui_buzzer, ui_face, say});
    /* What flash holds; without a valid record, the defaults, so only real changes are written. */
    store_t saved = {app.sched.minute, app.sched.days, app.sched.enabled, app.speed, app.snooze_min};
    if (store_load(&saved)) {
        app_set_alarm(&app, saved.minute, saved.days, saved.enabled);
        app.speed = saved.speed;
        app.snooze_min = saved.snooze_min;
        printf("saved alarm %02u:%02u days 0x%02x %s, speed %u, snooze %u min\n", saved.minute / 60, saved.minute % 60, saved.days, saved.enabled ? "on" : "off",
               saved.speed, saved.snooze_min);
    }
    static uint8_t fb[VIEW_BYTES];
    view_draw(fb, &app, 0, 0, 0); /* show something during the Wi-Fi connect */
    ui_screen(fb);
    ui_tick(0);

    if (cyw43_arch_init())
        return 1;
    cyw43_arch_enable_sta_mode();
    if (cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASS, WIFI_AUTH, 30000))
        printf("wifi failed\n");
    else
        printf("wifi up, ip %s\n", ip4addr_ntoa(netif_ip4_addr(netif_list)));
    cyw43_arch_lwip_begin();
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "pool.ntp.org");
    sntp_init();
    cyw43_arch_lwip_end();

    proto_msg_t msg;
    char line[48];
    uint32_t next_wifi = 15000, next_screen = 0, next_status = 0;
    uint32_t beats = motion_beats(), beat_at = to_ms_since_boot(get_absolute_time());
    watchdog_enable(WATCHDOG_MS, true);

    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (motion_beats() != beats) {
            beats = motion_beats();
            beat_at = now;
        }
        if (now - beat_at < MOTION_STALL_MS)
            watchdog_update();
        while (motion_receive(&msg))
            app_rx(&app, &msg, now);
        if (cloud_poll(line, sizeof line)) {
            uint32_t t = local_now(now);
            printf("cmd '%s' at %02lu:%02lu:%02lu\n", line, (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60));
            if (cmd_run(&app, line, now))
                cloud_publish("bad command");
            store_t now_set = {app.sched.minute, app.sched.days, app.sched.enabled, app.speed, app.snooze_min};
            if (memcmp(&now_set, &saved, sizeof saved)) {
                saved = now_set;
                store_save(&saved);
            }
        }
        uint32_t local = local_now(now);
        app_tick(&app, local, now);
        int wifi = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
        if ((int32_t)(now - next_screen) >= 0) {
            next_screen = now + 250;
            view_draw(fb, &app, local, now, wifi);
            ui_screen(fb);
        }
        ui_tick(now);
        if ((int32_t)(now - next_status) >= 0) {
            next_status = now + 3000; /* one window per server poll */
            char st[24] = "";
            if (app.link_report == LINK_UP)
                snprintf(st, sizeof st, "%u.%u.%u", app.ctl_state, app_take_flags(&app), app.batt_mv);
            cloud_status(st);
        }
        if ((int32_t)(now - next_wifi) >= 0) {
            next_wifi = now + 15000;
            if (!wifi)
                cyw43_arch_wifi_connect_async(WIFI_SSID, WIFI_PASS, WIFI_AUTH);
        }
        cyw43_arch_poll();
        logq_flush();
        /* Pace the loop. A busy wait, not sleep_ms: sleep_ms waits for a timer event, and in Wokwi
         * that wake-up was sometimes lost, freezing the loop. */
        busy_wait_us(1000);
    }
}
