#!/usr/bin/env python3
"""Simulator tests for the bot (Wokwi CLI).

Needs WOKWI_CLI_TOKEN in the environment and the serial-command Wokwi build:
    cmake -S comms -B build/wokwi -DWOKWI=ON -DCLOUD=serial && cmake --build build/wokwi
Run from the repo root:  python3 tests/sim/run.py   (about 10 minutes)
The simulation runs at roughly a tenth of real time and Wokwi's free plan stops a run after
5 real minutes, so each scenario covers under 30 simulated seconds. Anything slower (snooze
re-ringing, a scheduled alarm firing, the 5-minute ring timeout) is covered by `make test`.
Screenshots and the eye-signal recording land in build/sim/.
"""
import json, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIM = os.path.join(ROOT, "tests", "sim")
OUT = os.path.join(ROOT, "build", "sim")
CLI = os.environ.get("WOKWI_CLI", os.path.expanduser("~/.wokwi/bin/wokwi-cli"))
sys.path.insert(0, SIM)
import ws2812  # noqa: E402

results = []


def check(name, ok, detail=""):
    results.append((name, ok))
    print(f"  {'PASS' if ok else 'FAIL'}  {name}{'  - ' + detail if detail and not ok else ''}")


def scenario(name, yaml, sim_timeout_ms, extra=()):
    print(f"\n{name}")
    p = subprocess.run([CLI, ROOT, "--timeout", str(sim_timeout_ms), "--scenario", os.path.join(SIM, yaml), *extra],
                       capture_output=True, text=True, timeout=sim_timeout_ms / 1000 * 3 + 60)
    out = p.stdout + p.stderr
    ok = "Scenario completed successfully" in out
    check(yaml, ok, (out.strip().splitlines() or ["no output"])[-1])
    return out


def eyes():
    """The neopixel panels do not show in Wokwi screenshots, so record GP6 and decode the frames.
    Both panels are chained on GP6: each frame is the left eye's 64 pixels, then the right eye's."""
    print("\neye panels (decoded from the data pins)")
    d = json.load(open(os.path.join(ROOT, "diagram.json")))
    d["parts"].append({"type": "wokwi-logic-analyzer", "id": "logic1", "top": 250, "left": 0, "attrs": {}})
    d["connections"] += [["pico:GP6", "logic1:D0", "", []], ["pico:GND.6", "logic1:GND", "", []]]
    diag = os.path.join(OUT, "diagram_logic.json")
    json.dump(d, open(diag, "w"))
    vcd = os.path.join(OUT, "eyes.vcd")
    if os.path.exists(vcd):
        os.remove(vcd)  # never decode a recording from an earlier run
    scenario("  ring with a logic analyzer on the eyes", "eyes.yaml", 30000, ["--diagram-file", diag, "--vcd-file", vcd])
    if not results[-1][1] or not os.path.exists(vcd):
        return
    awake = ["..####..", ".######.", "########", "###..###", "###..###", "########", ".######.", "..####.."]
    blink = ["........", "........", "........", "........", "########", ".######.", "........", "........"]
    angry = ["#.......", "###.....", "#####...", "#######.", "###..###", "###..###", ".######.", "..####.."]
    frames, highs = ws2812.frames(vcd, "D0")
    whole = [f for f in frames if len(f) == 2 * 1536]
    check("GP6: whole 128-pixel frames sent", len(whole) >= 3, f"{len(whole)} frames")
    check("GP6: WS2812 pulse widths", all(250 <= h <= 950 for h in highs[5:-1]), "pulse outside 0.25-0.95 us")
    for sig, half, mirror in (("left eye", 0, False), ("right eye", 1, True)):
        good = [f[half * 1536:(half + 1) * 1536] for f in whole]
        shapes = [ws2812.shape(f, serpentine=True) for f in good]
        want = lambda rows: [r[::-1] for r in rows] if mirror else rows  # noqa: E731
        check(f"{sig}: awake or blinking face before the alarm", shapes[0] in (want(awake), want(blink)), "\n".join(shapes[0]))
        last = good[-1]
        check(f"{sig}: angry face while ringing", shapes[-1] == want(angry), "\n".join(shapes[-1]))
        check(f"{sig}: angry face is red only", ws2812.colours(last) <= {"red", "off"}, str(ws2812.colours(last)))


def main():
    if not os.environ.get("WOKWI_CLI_TOKEN"):
        sys.exit("set WOKWI_CLI_TOKEN (wokwi.com > Dashboard > CI)")
    os.makedirs(OUT, exist_ok=True)
    scenario("boot, ring, buzzer, stop", "boot_ring.yaml", 40000)
    scenario("snooze, settings, bad input", "snooze_settings.yaml", 40000)
    eyes()
    failed = [n for n, ok in results if not ok]
    print(f"\n{len(results) - len(failed)} passed, {len(failed)} failed. Screenshots in build/sim/.")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
