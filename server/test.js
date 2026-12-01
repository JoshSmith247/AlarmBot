// Server tests: node --test test.js (or `make test-server` from the repo root).
import assert from "node:assert/strict";
import { rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { after, before, test } from "node:test";

const STATE_FILE = `${tmpdir()}/alarmbot-test-${process.pid}.json`;
process.env.STATE_FILE = STATE_FILE;
process.env.KEY = "k";
const { server } = await import("./server.js");

let base;
before(() => new Promise((r) => server.listen(0, () => ((base = `http://127.0.0.1:${server.address().port}`), r()))));
after(() => {
    server.close();
    rmSync(STATE_FILE, { force: true });
});

const poll = (q = "") => fetch(`${base}/poll?key=k&${q}`).then((r) => r.text());
const cmd = (body) => fetch(`${base}/api/cmd?key=k`, { method: "POST", body }).then((r) => r.status);
const state = () => fetch(`${base}/api/state?key=k`).then((r) => r.json());

test("static files are served without a key, with the right types", async () => {
    for (const [path, type] of [["/", "text/html"], ["/manifest.webmanifest", "application/manifest+json"], ["/sw.js", "text/javascript"], ["/icon-512.png", "image/png"]]) {
        const r = await fetch(base + path);
        assert.equal(r.status, 200, path);
        assert.equal(r.headers.get("content-type"), type, path);
    }
});

test("the API needs the key", async () => {
    assert.equal((await fetch(`${base}/poll`)).status, 401);
    assert.equal((await fetch(`${base}/api/state?key=wrong`)).status, 401);
    assert.equal((await fetch(`${base}/api/cmd`, { method: "POST", body: "ring" })).status, 401);
    assert.equal((await fetch(`${base}/poll`, { headers: { "x-key": "k" } })).status, 200);
    assert.equal((await fetch(`${base}/nope?key=k`)).status, 404);
});

test("a booting bot gets every setting", async () => {
    await poll("boot=0"); // drain anything queued
    assert.equal(await poll("boot=1"), "off\nspeed 60\nsnoozemin 9\n");
    assert.equal(await poll("boot=0"), "");
});

test("commands are validated and normalised", async () => {
    for (const bad of ["", "bogus", "set 25:00", "set 7:60", "set 7:30 SMTWTF", "set 7:30 -------", "set 7:30 SMTWTF1", "speed 5", "speed 101", "speed x", "snoozemin 0", "snoozemin 31", "ring now"])
        assert.equal(await cmd(bad), 400, JSON.stringify(bad));
    assert.equal(await poll(), "");
    assert.equal(await cmd("set 6:45 -mtwtf-"), 200);
    assert.equal(await cmd("set 7:5"), 400);
    assert.equal(await poll(), "set 06:45 -MTWTF-\n");
    const s = await state();
    assert.equal(s.alarm, "06:45");
    assert.equal(s.days, "-MTWTF-");
    assert.equal(s.enabled, true);
    assert.equal(await cmd("set 7:05"), 200);
    assert.equal((await state()).days, "SMTWTFS"); // no days means every day
    await poll();
});

test("the newest setting wins in the queue; actions keep their order", async () => {
    for (const c of ["speed 80", "ring", "speed 90", "snoozemin 5", "snooze", "set 6:00", "off"]) assert.equal(await cmd(c), 200, c);
    assert.equal(await poll(), "ring\nspeed 90\nsnoozemin 5\nsnooze\nset 06:00 SMTWTFS\noff\n");
    const s = await state();
    assert.equal(s.speed, 90);
    assert.equal(s.snoozeMin, 5);
    assert.equal(s.enabled, false);
    assert.equal(s.alarm, "06:00");
});

test("a reboot replaces queued settings but keeps queued actions", async () => {
    await cmd("set 7:30 S-----S");
    await cmd("ring");
    assert.equal(await poll("boot=1"), "set 07:30 S-----S\nspeed 90\nsnoozemin 5\nring\n");
});

test("events drive ringing, snoozed and motion-board state", async () => {
    await poll("say=ringing");
    let s = await state();
    assert.equal(s.ringing, true);
    assert.equal(s.online, true);
    await poll("say=snoozed");
    s = await state();
    assert.deepEqual([s.ringing, s.snoozed], [false, true]);
    await poll("say=ringing");
    assert.deepEqual([(await state()).ringing, (await state()).snoozed], [true, false]);
    for (const end of ["stopped", "caught", "timeout"]) {
        await poll("say=ringing");
        await poll(`say=${end}`);
        assert.equal((await state()).ringing, false, end);
    }
    await poll("say=ringing");
    await poll("boot=1");
    assert.equal((await state()).ringing, false); // a reboot is not ringing
    await poll("say=motion_board_lost");
    assert.equal((await state()).motion, false);
    await poll("say=motion_board_ok,alarm_set");
    s = await state();
    assert.equal(s.motion, true);
    assert.deepEqual(s.events.slice(-2).map((e) => e.text), ["motion board ok", "alarm set"]);
});

test("bot status is parsed from each poll", async () => {
    await poll("bot=1.3.5640");
    assert.deepEqual((await state()).bot, { state: "fleeing", edge: true, obstacle: true, lifted: false, lowBattery: false, batteryMv: 5640 });
    await poll("bot=0.8.4400");
    assert.equal((await state()).bot.lowBattery, true);
    await poll("bot=2.4.0");
    assert.equal((await state()).bot.batteryMv, null); // 0 means not measured
    await poll("bot=");
    assert.equal((await state()).bot, null); // motion board not answering
    await poll("bot=junk");
    assert.equal((await state()).bot, null);
});

test("only the last 20 events are kept", async () => {
    await poll("say=" + Array.from({ length: 25 }, (_, i) => `e${i}`).join(","));
    const s = await state();
    assert.equal(s.events.length, 20);
    assert.equal(s.events.at(-1).text, "e24");
});

test("settings survive a server restart", async () => {
    const saved = JSON.parse((await import("node:fs")).readFileSync(STATE_FILE, "utf8"));
    assert.equal(saved.alarm, "07:30");
    assert.equal(saved.days, "S-----S");
    assert.equal(saved.speed, 90);
});
