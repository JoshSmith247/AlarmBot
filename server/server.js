import { createServer } from "node:http";
import { readFileSync, writeFileSync, existsSync, readdirSync } from "node:fs";

const KEY = process.env.KEY || "dev";
const FILE = process.env.STATE_FILE || new URL("./state.json", import.meta.url).pathname;
const TYPES = { html: "text/html", webmanifest: "application/manifest+json", js: "text/javascript", png: "image/png" };
const files = new Map(
    readdirSync(new URL("./public/", import.meta.url)).map((f) => [f === "index.html" ? "/" : "/" + f, [readFileSync(new URL("./public/" + f, import.meta.url)), TYPES[f.split(".").pop()]]]),
);

const state = { alarm: "07:30", days: "SMTWTFS", enabled: false, speed: 60, snoozeMin: 9, ringing: false, snoozed: false, motion: null, bot: null, events: [], seen: 0, ...(existsSync(FILE) && JSON.parse(readFileSync(FILE))) };
let queue = [];

const save = () => writeFileSync(FILE, JSON.stringify(state));
const stamp = () => new Date().toISOString();

const ALL_DAYS = "SMTWTFS";
const SETTINGS = /^(set|off|speed|snoozemin)\b/;

// Lines that bring a freshly booted bot up to date with the saved settings.
const settingsLines = () => [state.enabled ? `set ${state.alarm} ${state.days}` : "off", `speed ${state.speed}`, `snoozemin ${state.snoozeMin}`];

// Validates a command, updates the saved settings, and returns the line to queue (or null).
function command(line) {
    const set = /^set (\d{1,2}):(\d{2})(?: ([A-Za-z-]{7}))?$/.exec(line);
    const num = /^(speed|snoozemin) (\d{1,3})$/.exec(line);
    if (set && +set[1] < 24 && +set[2] < 60 && set[3] !== "-------") {
        state.alarm = `${set[1].padStart(2, "0")}:${set[2]}`;
        state.days = set[3] ? [...set[3]].map((c, i) => (c === "-" ? "-" : ALL_DAYS[i])).join("") : ALL_DAYS;
        state.enabled = true;
        line = `set ${state.alarm} ${state.days}`;
    } else if (num && num[1] === "speed" && +num[2] >= 10 && +num[2] <= 100) {
        state.speed = +num[2];
    } else if (num && num[1] === "snoozemin" && +num[2] >= 1 && +num[2] <= 30) {
        state.snoozeMin = +num[2];
    } else if (line === "off") {
        state.enabled = false;
    } else if (!["ring", "stop", "snooze"].includes(line)) {
        return null;
    }
    if (SETTINGS.test(line)) queue = queue.filter((c) => c.split(" ")[0] !== line.split(" ")[0]); // newest setting wins
    queue.push(line);
    save();
    return line;
}

const BOT_STATES = ["idle", "fleeing", "caught", "fault"];

// bot=<state>.<flags>.<mV> from the comms board, empty when the motion board is not answering.
function parseBot(text) {
    const m = /^(\d+)\.(\d+)\.(\d+)$/.exec(text || "");
    if (!m) return null;
    const flags = +m[2];
    return {
        state: BOT_STATES[+m[1]] || "unknown",
        edge: !!(flags & 1),
        obstacle: !!(flags & 2),
        lifted: !!(flags & 4),
        lowBattery: !!(flags & 8),
        batteryMv: +m[3] || null,
    };
}

function body(req) {
    return new Promise((resolve) => {
        let s = "";
        req.on("data", (c) => (s += c));
        req.on("end", () => resolve(s.trim()));
    });
}

const server = createServer(async (req, res) => {
    const url = new URL(req.url, "http://x");
    const send = (code, text, type = "text/plain") => {
        res.writeHead(code, { "Content-Type": type, "Content-Length": Buffer.byteLength(text) });
        res.end(text);
    };

    if (files.has(url.pathname)) return send(200, ...files.get(url.pathname));
    if ((url.searchParams.get("key") || req.headers["x-key"]) !== KEY) return send(401, "bad key\n");

    if (url.pathname === "/poll") {
        if (url.searchParams.get("boot") === "1") {
            queue = [...settingsLines(), ...queue.filter((c) => !SETTINGS.test(c))];
            state.ringing = false; // the bot restarted, so it is not ringing
            state.snoozed = false;
            state.motion = null; // unknown until the bot reports it
        }
        for (const e of (url.searchParams.get("say") || "").split(",").filter(Boolean)) {
            const text = e.replaceAll("_", " ");
            state.events.push({ t: stamp(), text });
            if (text === "ringing") [state.ringing, state.snoozed] = [true, false];
            if (text === "snoozed") [state.ringing, state.snoozed] = [false, true];
            if (["stopped", "caught", "timeout"].includes(text)) [state.ringing, state.snoozed] = [false, false];
            if (text === "motion board ok") state.motion = true;
            if (text === "motion board lost") state.motion = false;
        }
        state.bot = parseBot(url.searchParams.get("bot"));
        state.events = state.events.slice(-20);
        state.seen = Date.now();
        save();
        const out = queue.map((c) => c + "\n").join("");
        queue = [];
        return send(200, out);
    }
    if (url.pathname === "/api/state") {
        const online = Date.now() - state.seen < 10000;
        const live = { ringing: online && state.ringing, snoozed: online && state.snoozed, motion: online ? state.motion : null, bot: online ? state.bot : null };
        return send(200, JSON.stringify({ ...state, online, ...live }), "application/json");
    }
    if (url.pathname === "/api/cmd" && req.method === "POST")
        return command(await body(req)) ? send(200, "ok\n") : send(400, "unknown command\n");
    send(404, "not found\n");
});

if (process.argv[1] === new URL(import.meta.url).pathname) {
    const port = process.env.PORT || 3000;
    server.listen(port, () => console.log(`alarmbot server on :${port}, key "${KEY}"`));
}
export { server };
