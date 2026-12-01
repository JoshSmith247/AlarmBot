#include <stdio.h>
#include "lwip/apps/sntp.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#include "app.h"
#include "cloud.h"
#include "cmd.h"
#ifdef WOKWI
#include "config_wokwi.h"
#else
#include "config.h"
#endif
#include "pins.h"
#include "store.h"
#include "tz.h"
#include "ui.h"

#ifndef TZ_DST
#define TZ_DST TZ_DST_NONE
#endif

#define WIFI_AUTH (sizeof WIFI_PASS > 1 ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN)

static uint32_t clock_s, clock_at_ms;

void ntp_set(uint32_t sec)
{
    clock_s = sec;
    clock_at_ms = to_ms_since_boot(get_absolute_time());
    uint32_t t = sec + tz_offset(sec, TZ_OFFSET_S, TZ_DST);
    printf("ntp sync, local %02lu:%02lu:%02lu\n", (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60));
}

static uint32_t local_now(uint32_t now)
{
    if (!clock_s)
        return 0;
    uint32_t utc = clock_s + (now - clock_at_ms) / 1000;
    return utc + tz_offset(utc, TZ_OFFSET_S, TZ_DST);
}

static void send(uint8_t type, const uint8_t *p, uint8_t len)
{
    uint8_t f[PROTO_MAX_FRAME];
    uart_write_blocking(PROTO_UART, f, proto_encode(type, p, len, f));
}

static void say(const char *msg)
{
    cloud_publish(msg);
}

int main(void)
{
    stdio_init_all();
    uart_init(PROTO_UART, PROTO_BAUD);
    gpio_set_function(PIN_UART_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_UART_RX, GPIO_FUNC_UART);
    ui_init();
    cloud_init();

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

    app_t app;
    app_init(&app, &(app_io_t){send, ui_buzzer, ui_face, say});
    uint16_t saved_minute = 0;
    uint8_t saved_on = 0;
    if (store_load(&saved_minute, &saved_on)) {
        app_set_alarm(&app, saved_minute, saved_on);
        printf("saved alarm %02u:%02u %s\n", saved_minute / 60, saved_minute % 60, saved_on ? "on" : "off");
    }
    proto_rx_t rx = {0};
    proto_msg_t msg;
    char line[48];
    uint32_t next_wifi = 15000;

    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());
        while (uart_is_readable(PROTO_UART))
            if (proto_feed(&rx, uart_getc(PROTO_UART), &msg) == 1)
                app_rx(&app, &msg, now);
        if (cloud_poll(line, sizeof line)) {
            uint32_t t = local_now(now);
            printf("cmd '%s' at %02lu:%02lu:%02lu\n", line, (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60));
            if (cmd_run(&app, line, now))
                cloud_publish("bad command");
            if (app.sched.minute != saved_minute || app.sched.enabled != saved_on) {
                saved_minute = app.sched.minute;
                saved_on = app.sched.enabled;
                store_save(saved_minute, saved_on);
            }
        }
        app_tick(&app, local_now(now), now);
        if ((int32_t)(now - next_wifi) >= 0) {
            next_wifi = now + 15000;
            if (cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) != CYW43_LINK_UP)
                cyw43_arch_wifi_connect_async(WIFI_SSID, WIFI_PASS, WIFI_AUTH);
        }
        cyw43_arch_poll();
        sleep_ms(1); /* idle the core; UART FIFO (32 B at 115200) lasts ~2.7 ms */
    }
}
