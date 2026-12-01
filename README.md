# AlarmBot

A Pico 2W handles Wi-Fi and the cloud, a Pico 2 handles motion. They talk over UART.

| Dir | What | Board |
|---|---|---|
| `comms/` | Wi-Fi, NTP, alarm schedule, commands, buzzer, face | Pico 2W (`pico2_w`) |
| `control/` | Servos, edge and sonar sensors, IMU pick-up, flee state machine | Pico 2 (`pico2`) |
| `common/` | UART frame protocol shared by both | |
| `cad/` | Printable parts, one folder per group | |
| `server/` | Node command server and phone page (no dependencies) | your laptop or a host |
| `docs/` | Protocol spec | |

## Build

Needs the Pico SDK (`PICO_SDK_PATH`) and an ARM toolchain.

    cp comms/config.example.h comms/config.h   # then fill in Wi-Fi
    cmake -S comms -B build/comms && cmake --build build/comms
    cmake -S control -B build/control && cmake --build build/control

Simulate the comms board in [Wokwi](https://docs.wokwi.com/vscode/getting-started) (VS Code extension; `wokwi.toml` and `diagram.json` are at the repo root):

    cmake -S comms -B build/wokwi -DWOKWI=ON && cmake --build build/wokwi
    cd server && node server.js        # then "Wokwi: Start Simulator" in VS Code

The simulated Pico 2 W joins `Wokwi-GUEST` and polls `host.wokwi.internal:3000` (settings in `comms/config_wokwi.h`). Reaching your own machine needs the Wokwi Private Gateway, which is a paid feature; on the free plan, point `SERVER_HOST` at a server reachable from the internet. Only the comms board is simulated, so it will report the control link as down.

Layout: `fsm`, `lift`, `ctl` (control) and `app`, `cmd`, `sched` (comms) are plain C with no SDK calls. `hw.c`, `ui.c`, `cloud_serial.c` and the `main.c` files are the Pico layer.

Commands are text lines (`set 07:30`, `off`, `stop`, `ring`). The comms board polls `server/` every 3 s over plain HTTP, gets the queued lines back and runs them through `cmd_run`. It reports events (`ringing`, `caught`) on the same request. On boot it asks the server to resend the saved alarm, so a reboot does not lose it. Build with `-DCLOUD=serial` to take the same lines from USB serial instead.

Server:

    cd server && KEY=secret node server.js     # page on http://<host>:3000

The page is an installable PWA (manifest, icons, service worker). Full install needs HTTPS; over plain HTTP, iOS Safari's Add to Home Screen still gives a standalone icon, but the service worker does not run.

Set `SERVER_HOST`, `SERVER_PORT`, `SERVER_KEY` and `TZ_DST` in `comms/config.h`. The Pico and the server must be on the same network, or the server must be reachable from it. The link is plain HTTP, so use a private network or add TLS before exposing it.

The comms board keeps the alarm in its last flash sector, so after a power cut it still rings without the server (once NTP has set the clock). `TZ_OFFSET_S` is standard time and `TZ_DST` picks the daylight saving rule (`TZ_DST_US`, `TZ_DST_EU` or `TZ_DST_NONE`). The comms board reports `motion board ok` / `motion board lost` as the control board's heartbeats come and go, and the page shows it.

Not done yet: TLS to a hosted server, OLED and eye matrices (`ui_face` only prints), keeping time without the network. Firmware compiles for both boards but has not run on hardware.
