// A tiny stand-in for the C++ backend, implementing API_SPECIFICATION.md for browser tests:
// create a lesson, stream its events (SSE) with delays, serve WAV audio with Range support.
// It exists so CI can test the web app in a real browser without building the C++ server.
// The same end-to-end test also runs against the REAL backend (see e2e/README.md), which is what
// keeps this file honest.
import { createHash, randomBytes } from "node:crypto";
import { createServer } from "node:http";

const PORT = Number(process.env.MOCK_BACKEND_PORT ?? 18181);
const STEP_MS = Number(process.env.MOCK_STEP_MS ?? 250); // time between parts

/** A mono 16-bit 8 kHz sine tone of `seconds` length: a valid WAV the browser can decode. */
function wav(seconds, hertz) {
  const rate = 8000;
  const samples = Math.round(seconds * rate);
  const data = Buffer.alloc(samples * 2);
  for (let i = 0; i < samples; i++) data.writeInt16LE(Math.round(Math.sin((2 * Math.PI * hertz * i) / rate) * 8000), i * 2);
  const header = Buffer.alloc(44);
  header.write("RIFF", 0);
  header.writeUInt32LE(36 + data.length, 4);
  header.write("WAVEfmt ", 8);
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20); // PCM
  header.writeUInt16LE(1, 22); // mono
  header.writeUInt32LE(rate, 24);
  header.writeUInt32LE(rate * 2, 28);
  header.writeUInt16LE(2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36);
  header.writeUInt32LE(data.length, 40);
  return Buffer.concat([header, data]);
}

const PARTS = [
  { kind: "introduction", display: "Ohm's law", spoken: "Let's see how voltage, current and resistance connect.", seconds: 2.0, hz: 440 },
  { kind: "equation_walkthrough", display: "$$V = I R$$", spoken: "Voltage equals current times resistance.", seconds: 2.0, hz: 550 },
  { kind: "recap", display: "Recap: voltage is current times resistance.", spoken: "To recap, voltage is current times resistance.", seconds: 2.0, hz: 660 },
];
const audio = new Map(); // hash -> Buffer
const segments = PARTS.map((p, index) => {
  const bytes = wav(p.seconds, p.hz);
  const hash = createHash("sha256").update(bytes).digest("hex");
  audio.set(hash, bytes);
  return {
    index,
    kind: p.kind,
    display_text: p.display,
    spoken_text: p.spoken,
    audio_url: `/api/v1/audio/${hash}.wav`,
    duration_ms: Math.round(p.seconds * 1000),
  };
});

/** id -> { status, title, shown, language, level, created, timer } */
const lessons = new Map();

function advance(id) {
  const lesson = lessons.get(id);
  if (!lesson || lesson.status !== "generating") return;
  if (lesson.shown === 0 && lesson.title === "") lesson.title = "Ohm's law";
  else if (lesson.shown < segments.length) lesson.shown += 1;
  else {
    lesson.status = "completed";
    return;
  }
  lesson.timer = setTimeout(() => advance(id), STEP_MS);
}

function lessonJson(id) {
  const l = lessons.get(id);
  return {
    id,
    status: l.status,
    title: l.title,
    language: l.language,
    level: l.level,
    error: null,
    created_at: l.created,
    updated_at: l.created,
    segments: segments.slice(0, l.shown),
  };
}

/** The same events as the real server's replay_events(): ids 1.., title first, terminal last. */
function events(id) {
  const l = lessons.get(id);
  const out = [];
  if (l.title !== "") out.push(["lesson.title", { title: l.title }]);
  for (const s of segments.slice(0, l.shown)) out.push(["segment.ready", s]);
  if (l.status === "completed") out.push(["lesson.completed", { status: "completed", title: l.title, segment_count: segments.length }]);
  if (l.status === "cancelled") out.push(["lesson.cancelled", { status: "cancelled" }]);
  return out;
}

function send(res, status, body, headers = {}) {
  const text = body === undefined ? "" : JSON.stringify(body);
  res.writeHead(status, { "Content-Type": "application/json", "Cache-Control": "no-store", ...headers });
  res.end(text);
}
const error = (res, status, code, message) => send(res, status, { error: { code, message, retryable: false, request_id: "req_mock" } });

const server = createServer((req, res) => {
  const url = new URL(req.url ?? "/", "http://x");
  const path = url.pathname;
  let match;

  if (req.method === "GET" && path === "/api/v1/health") return send(res, 200, { status: "ok", service: "podclass-mock" });

  if (req.method === "POST" && path === "/api/v1/lessons") {
    let raw = "";
    req.on("data", (c) => (raw += c));
    req.on("end", () => {
      let body;
      try {
        body = JSON.parse(raw);
      } catch {
        return error(res, 400, "invalid_argument", "the request body is not valid JSON");
      }
      if (typeof body.notes !== "string" || body.notes.trim() === "") return error(res, 400, "invalid_argument", "notes must not be empty");
      const id = "lsn_" + randomBytes(8).toString("hex");
      lessons.set(id, { status: "generating", title: "", shown: 0, language: body.language ?? "en", level: body.level ?? "undergraduate", created: Math.floor(Date.now() / 1000) });
      advance(id);
      send(res, 202, { id, status: "generating", links: { self: `/api/v1/lessons/${id}` } }, { Location: `/api/v1/lessons/${id}` });
    });
    return;
  }

  if (req.method === "GET" && (match = /^\/api\/v1\/lessons\/(lsn_[0-9a-f]{16})$/.exec(path))) {
    return lessons.has(match[1]) ? send(res, 200, lessonJson(match[1])) : error(res, 404, "not_found", "no such lesson");
  }

  if (req.method === "POST" && (match = /^\/api\/v1\/lessons\/(lsn_[0-9a-f]{16})\/cancel$/.exec(path))) {
    const l = lessons.get(match[1]);
    if (!l) return error(res, 404, "not_found", "no such lesson");
    if (l.status !== "generating") return error(res, 409, "conflict", "the lesson already finished");
    l.status = "cancelled";
    clearTimeout(l.timer);
    return send(res, 202, { id: match[1], status: "cancelling" });
  }

  if (req.method === "GET" && (match = /^\/api\/v1\/lessons\/(lsn_[0-9a-f]{16})\/events$/.exec(path))) {
    const id = match[1];
    if (!lessons.has(id)) return error(res, 404, "not_found", "no such lesson");
    res.writeHead(200, { "Content-Type": "text/event-stream", "Cache-Control": "no-cache", "X-Accel-Buffering": "no" });
    res.write("retry: 3000\n\n");
    let last = Number(req.headers["last-event-id"] ?? 0) || 0;
    const tick = setInterval(() => {
      const all = events(id);
      all.forEach(([name, data], i) => {
        if (i + 1 > last) res.write(`id: ${i + 1}\nevent: ${name}\ndata: ${JSON.stringify(data)}\n\n`);
      });
      last = Math.max(last, all.length);
      if (["lesson.completed", "lesson.cancelled"].includes(all.at(-1)?.[0] ?? "")) {
        clearInterval(tick);
        res.end();
      }
    }, 50);
    req.on("close", () => clearInterval(tick));
    return;
  }

  if (req.method === "GET" && (match = /^\/api\/v1\/audio\/([0-9a-f]{64})\.wav$/.exec(path))) {
    const bytes = audio.get(match[1]);
    if (!bytes) return error(res, 404, "not_found", "no such audio");
    const range = /^bytes=(\d*)-(\d*)$/.exec(req.headers.range ?? "");
    const base = { "Content-Type": "audio/wav", "Accept-Ranges": "bytes", ETag: `"${match[1]}"`, "Cache-Control": "public, max-age=31536000, immutable" };
    if (range && (range[1] !== "" || range[2] !== "")) {
      let first = range[1] === "" ? bytes.length - Number(range[2]) : Number(range[1]);
      let last = range[1] === "" || range[2] === "" ? bytes.length - 1 : Math.min(Number(range[2]), bytes.length - 1);
      if (first >= bytes.length || first > last) {
        res.writeHead(416, { ...base, "Content-Range": `bytes */${bytes.length}` });
        return res.end();
      }
      res.writeHead(206, { ...base, "Content-Range": `bytes ${first}-${last}/${bytes.length}`, "Content-Length": last - first + 1 });
      return res.end(bytes.subarray(first, last + 1));
    }
    res.writeHead(200, { ...base, "Content-Length": bytes.length });
    return res.end(bytes);
  }

  return error(res, 404, "not_found", "no such route");
});

server.listen(PORT, "127.0.0.1", () => console.log(`mock backend on http://127.0.0.1:${PORT}`));
for (const signal of ["SIGINT", "SIGTERM"]) process.on(signal, () => process.exit(0));
