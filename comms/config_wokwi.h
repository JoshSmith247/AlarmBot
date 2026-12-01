#pragma once
/* Used instead of config.h when built with -DWOKWI=ON. Wokwi-GUEST is the
 * simulator's open access point; host.wokwi.internal is the machine running
 * the Wokwi Private Gateway (bundled with the VS Code extension). */
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASS ""
#define TZ_OFFSET_S (-6 * 3600) /* standard time, without DST */
#define TZ_DST TZ_DST_US        /* TZ_DST_NONE, TZ_DST_US or TZ_DST_EU */
#define SERVER_HOST "host.wokwi.internal"
#define SERVER_PORT 3000
#define SERVER_KEY "dev"
