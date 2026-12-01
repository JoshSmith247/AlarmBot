# AlarmBot

A Pico 2W handles Wi-Fi and the cloud, a Pico 2 handles motion. They talk over UART.

| Dir | What | Board |
|---|---|---|
| `comms/` | Wi-Fi, NTP, alarm schedule, commands, buzzer, OLED, eye matrices | Pico 2W (`pico2_w`) |
| `control/` | Servos, edge and sonar sensors, IMU pick-up, flee state machine, battery, standby | Pico 2 (`pico2`) |
| `common/` | UART frame protocol shared by both | |
| `cad/` | Printable parts, one folder per group | |
| `server/` | Node command server and phone page (no dependencies) | your laptop or a host |
| `docs/` | Protocol spec | |

## Build

Needs the Pico SDK (`PICO_SDK_PATH`) and an ARM toolchain.

    cp comms/config.example.h comms/config.h   # then fill in Wi-Fi
    cmake -S comms -B build/comms && cmake --build build/comms
    cmake -S control -B build/control && cmake --build build/control

Tests (host only, no SDK needed; C code runs under the address and undefined-behaviour sanitizers):

    make test        # protocol, control, comms, both boards end to end, server
    make screens     # print the OLED screens and eye frames as text art

Simulate the comms board in [Wokwi](https://docs.wokwi.com/vscode/getting-started) (VS Code extension; `wokwi.toml` and `diagram.json` are at the repo root):

    cmake -S comms -B build/wokwi -DWOKWI=ON && cmake --build build/wokwi
    cd server && node server.js        # then "Wokwi: Start Simulator" in VS Code

Simulator tests (needs `WOKWI_CLI_TOKEN` and the `-DCLOUD=serial` build below): `python3 tests/sim/run.py`. They boot the board, check Wi-Fi, NTP and the link report, ring and stop with the buzzer pin checked, snooze, reject bad input, screenshot the OLED, and decode the eye panels' data signal (Wokwi's screenshots do not show those panels). The simulation runs at about a tenth of real time and the free plan stops a run after 5 real minutes, so anything slower than ~30 simulated seconds is left to `make test`. In Wokwi builds the console is UART0 (GP0/GP1) instead of USB, the eyes run at full brightness, and the alarm is not written to flash (erasing flash stalls the simulator).

Add `-DCLOUD=serial` to that first command to type commands (`ring`, `snooze`, `set 07:30 -MTWTF-`, ...) into the Wokwi serial terminal instead of polling a server. The diagram has the OLED and both eye matrices.

The simulated Pico 2 W joins `Wokwi-GUEST` and polls `host.wokwi.internal:3000` (settings in `comms/config_wokwi.h`). Reaching your own machine needs the Wokwi Private Gateway, which is a paid feature; on the free plan, point `SERVER_HOST` at a server reachable from the internet. Only the comms board is simulated, so it will report the control link as down.

Layout: `fsm`, `lift`, `ctl` (control) and `app`, `cmd`, `sched`, `tz`, `view`, `eyes` (comms) are plain C with no SDK calls. `hw.c`, `ui.c`, `cloud_serial.c` and the `main.c` files are the Pico layer.

Commands are text lines: `set 07:30` (every day) or `set 07:30 -MTWTF-` (Sunday first, `-` for off), `off`, `ring`, `stop`, `snooze`, `speed 10-100` (flee speed), `snoozemin 1-30`. The comms board polls `server/` every 3 s over plain HTTP, gets the queued lines back and runs them through `cmd_run`. It reports events (`ringing`, `snoozed`, `caught`, `battery low`, ...) and the motion board's state, flags and battery voltage on the same request. On boot it asks the server to resend the saved alarm and settings. Build with `-DCLOUD=serial` to take the same lines from USB serial instead.

Server:

    cd server && KEY=secret node server.js     # page on http://<host>:3000

The page is an installable PWA (manifest, icons, service worker). Full install needs HTTPS; over plain HTTP, iOS Safari's Add to Home Screen still gives a standalone icon, but the service worker does not run.

Set `SERVER_HOST`, `SERVER_PORT`, `SERVER_KEY` and `TZ_DST` in `comms/config.h`. The Pico and the server must be on the same network, or the server must be reachable from it. The link is plain HTTP, so use a private network or add TLS before exposing it.

The comms board keeps the alarm and settings in its last flash sector, so after a power cut it still rings without the server (once NTP has set the clock). `TZ_OFFSET_S` is standard time and `TZ_DST` picks the daylight saving rule (`TZ_DST_US`, `TZ_DST_EU` or `TZ_DST_NONE`). The comms board reports `motion board ok` / `motion board lost` as the control board's heartbeats come and go, and the page shows it.

Hardware-dependent settings are in `common/pins.h`: pins, buzzer polarity, OLED address, eye panel wiring order (`EYES_SERPENTINE`, `EYES_ROTATE180`) and brightness (`EYES_LEVEL`), and the battery divider (`PIN_BATT`, `BATT_SCALE_X1000`; `BATT_LOW_MV` is in `control/ctl.h`). The control board goes to standby after 10 s idle (no sonar pings, no servo pulses) and wakes on `ALARM_START`; the wake line (GP6) is not used.

Not done yet: TLS to a hosted server, keeping time without the network, deep sleep. Firmware compiles for both boards but has not run on hardware.
