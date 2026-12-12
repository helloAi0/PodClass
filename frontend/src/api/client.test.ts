import { describe, expect, it, vi } from "vitest";
import { jsonResponse, lesson, segment, HASH, tutorAnswer, tutorSnapshot } from "../test/fakes";
import { ApiError, createApiClient, parseImageInfo, parseOcr } from "./client";

function clientWith(handler: (url: string, init?: RequestInit) => Response | Promise<Response>) {
  const fetchImpl = vi.fn((input: RequestInfo | URL, init?: RequestInit) =>
    Promise.resolve(handler(String(input), init)),
  );
  return { api: createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch }), fetchImpl };
}

describe("createLesson", () => {
  it("posts JSON and returns the id", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(202, { id: "lsn_x", status: "generating" }));
    const created = await api.createLesson({ notes: "Ohm", language: "en", level: "school" });
    expect(created.id).toBe("lsn_x");
    const [url, init] = fetchImpl.mock.calls[0]!;
    expect(url).toBe("/api/v1/lessons");
    expect(init?.method).toBe("POST");
    expect(new Headers(init?.headers).get("Content-Type")).toBe("application/json");
    expect(JSON.parse(String(init?.body))).toEqual({ notes: "Ohm", language: "en", level: "school" });
  });

  it("turns the error envelope into an ApiError", async () => {
    const { api } = clientWith(() =>
      jsonResponse(429, {
        error: { code: "rate_limited", message: "busy", retryable: true, request_id: "req_1" },
      }),
    );
    const error = await api.createLesson({ notes: "x" }).catch((e: unknown) => e);
    expect(error).toBeInstanceOf(ApiError);
    expect(error).toMatchObject({ status: 429, code: "rate_limited", retryable: true, requestId: "req_1" });
  });
});

describe("getLesson", () => {
  it("parses and validates a lesson", async () => {
    const wire = lesson({ status: "completed", title: "T", segments: [segment(0)] });
    const { api, fetchImpl } = clientWith(() => jsonResponse(200, wire));
    expect(await api.getLesson("lsn_0123456789abcdef")).toEqual(wire);
    expect(fetchImpl.mock.calls[0]![0]).toBe("/api/v1/lessons/lsn_0123456789abcdef");
  });

  it("rejects a response with the wrong shape instead of passing it on", async () => {
    const { api } = clientWith(() => jsonResponse(200, { id: "x", status: "weird" }));
    await expect(api.getLesson("x")).rejects.toMatchObject({ code: "bad_response" });
    const wrongSegment = lesson({ segments: [{ index: "0" } as never] });
    const second = clientWith(() => jsonResponse(200, wrongSegment));
    await expect(second.api.getLesson("x")).rejects.toMatchObject({ code: "bad_response" });
  });

  it("encodes the id so it cannot change the path", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(404, { error: { code: "not_found", message: "no" } }));
    await api.getLesson("../x?y").catch(() => undefined);
    expect(fetchImpl.mock.calls[0]![0]).toBe("/api/v1/lessons/..%2Fx%3Fy");
  });

  it("reports a network failure as a retryable ApiError with status 0", async () => {
    const api = createApiClient({ fetchImpl: (() => Promise.reject(new TypeError("down"))) as typeof fetch });
    await expect(api.getLesson("x")).rejects.toMatchObject({ status: 0, code: "network", retryable: true });
  });

  it("copes with a non-JSON error body (a proxy page)", async () => {
    const { api } = clientWith(() => new Response("<html>bad gateway</html>", { status: 502 }));
    await expect(api.getLesson("x")).rejects.toMatchObject({ status: 502, code: "http_error", retryable: true });
  });
});

describe("listLessons and cancel", () => {
  it("lists summaries", async () => {
    const { api, fetchImpl } = clientWith(() =>
      jsonResponse(200, {
        lessons: [{ id: "a", status: "completed", title: "T", language: "en", level: "school", created_at: 5, segment_count: 3 }],
        limit: 5,
        offset: 0,
      }),
    );
    const list = await api.listLessons(5, 0);
    expect(list[0]?.segment_count).toBe(3);
    expect(fetchImpl.mock.calls[0]![0]).toBe("/api/v1/lessons?limit=5&offset=0");
  });

  it("cancels with POST and no body", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(202, { id: "a", status: "cancelling" }));
    await api.cancelLesson("a");
    const [url, init] = fetchImpl.mock.calls[0]!;
    expect(url).toBe("/api/v1/lessons/a/cancel");
    expect(init?.method).toBe("POST");
  });
});

describe("urls", () => {
  it("builds the events URL and honours a base URL", () => {
    expect(createApiClient({ baseUrl: "http://h:1/" }).eventsUrl("lsn_1")).toBe("http://h:1/api/v1/lessons/lsn_1/events");
  });

  it("only ever hands out our own audio paths", () => {
    const api = createApiClient();
    expect(api.audioUrl(`/api/v1/audio/${HASH}.wav`)).toBe(`/api/v1/audio/${HASH}.wav`);
    expect(api.audioUrl(null)).toBeNull();
    for (const evil of [
      "https://evil.example/a.wav",
      "//evil.example/a.wav",
      "javascript:alert(1)",
      "/api/v1/audio/../../x.wav",
      `/api/v1/audio/${HASH}.wav?x=1`,
      "/api/v1/audio/short.wav",
    ]) {
      expect(api.audioUrl(evil)).toBeNull();
    }
  });
});

describe("tutor calls", () => {
  const ID = "lsn_0123456789abcdef";

  it("reads the state and validates every field", async () => {
    const wire = tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 1, offset_ms: 900 }, answers: [tutorAnswer()] });
    const { api, fetchImpl } = clientWith(() => jsonResponse(200, wire));
    expect(await api.getTutor(ID)).toEqual(wire);
    expect(fetchImpl.mock.calls[0]![0]).toBe(`/api/v1/lessons/${ID}/tutor`);
  });

  it("sends the exact place when interrupting", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(200, tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 1, offset_ms: 4200 } })));
    await api.tutorInterrupt(ID, { segment_index: 1, offset_ms: 4200 });
    const [url, init] = fetchImpl.mock.calls[0]!;
    expect(url).toBe(`/api/v1/lessons/${ID}/tutor/interrupt`);
    expect(init?.method).toBe("POST");
    expect(JSON.parse(String(init?.body))).toEqual({ segment_index: 1, offset_ms: 4200 });
  });

  it("sends only the style for a quick action and both for a typed question", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(202, tutorSnapshot({ state: "answering", active_answer: 1 })));
    await api.tutorAsk(ID, "   ", "simpler");
    await api.tutorAsk(ID, "Why?", "free");
    expect(JSON.parse(String(fetchImpl.mock.calls[0]![1]?.body))).toEqual({ style: "simpler" });
    expect(JSON.parse(String(fetchImpl.mock.calls[1]![1]?.body))).toEqual({ question: "Why?", style: "free" });
  });

  it("reads resume_at from the resume reply", async () => {
    const { api } = clientWith(() => jsonResponse(200, { ...tutorSnapshot(), resume_at: { segment_index: 2, offset_ms: 640 } }));
    expect((await api.tutorResume(ID)).resume_at).toEqual({ segment_index: 2, offset_ms: 640 });
  });

  it("reports a segment as finished", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(200, tutorSnapshot({ state: "completed" })));
    await api.tutorFinished(ID, 4);
    expect(fetchImpl.mock.calls[0]![0]).toBe(`/api/v1/lessons/${ID}/tutor/segment-finished`);
    expect(JSON.parse(String(fetchImpl.mock.calls[0]![1]?.body))).toEqual({ index: 4 });
  });

  it("refuses answers that do not have the promised shape", async () => {
    for (const wire of [
      { ...tutorSnapshot(), state: "dancing" },
      { ...tutorSnapshot(), answers: [{ ...tutorAnswer(), status: "maybe" }] },
      { ...tutorSnapshot(), answers: [{ ...tutorAnswer(), duration_ms: "3" }] },
      { ...tutorSnapshot(), active_answer: "1" },
      { ...tutorSnapshot(), resume_point: { segment_index: "1", offset_ms: 0 } },
      "not an object",
    ]) {
      const { api } = clientWith(() => jsonResponse(200, wire));
      await expect(api.getTutor(ID)).rejects.toMatchObject({ status: 0, code: "bad_response" });
    }
  });

  it("turns a refusal into an ApiError", async () => {
    const { api } = clientWith(() => jsonResponse(409, { error: { code: "conflict", message: "cannot resume while playing", retryable: false, request_id: "r" } }));
    await expect(api.tutorResume(ID)).rejects.toMatchObject({ status: 409, code: "conflict" });
  });
});

describe("photo endpoints", () => {
  const ID = "img_0123456789abcdef";
  it("refuses ids that are not ours before any request", async () => {
    const fetchImpl = vi.fn();
    const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
    await expect(api.readImage("../etc/passwd")).rejects.toBeInstanceOf(ApiError);
    await expect(api.deleteImage("img_zz")).rejects.toBeInstanceOf(ApiError);
    expect(api.imageUrl("../x")).toBeNull();
    expect(api.imageUrl(ID)).toBe(`/api/v1/images/${ID}`);
    expect(fetchImpl).not.toHaveBeenCalled();
  });

  it("treats a reader's missing flags as needing review and a missing confidence as unknown", () => {
    const result = parseOcr({
      image: ID,
      engine: "x",
      blocks: [
        { kind: "text", text: "a" },
        { kind: "math", text: "b", confidence: 1, needs_review: false },
        { kind: "poem", text: "c", confidence: 0.9, needs_review: false },
      ],
    });
    expect(result.blocks.map((b) => b.needs_review)).toEqual([true, true, false]);
    expect(result.blocks[0]?.confidence).toBe(0);
    expect(result.blocks[2]?.kind).toBe("text");
    expect(result.needs_review_count).toBe(2);
  });

  it("rejects an upload answer without a proper id", () => {
    expect(() => parseImageInfo({ id: "x", width: 1, height: 1 })).toThrow(ApiError);
    expect(parseImageInfo({ id: ID, width: 5, height: 6, exif_orientation: 99 }).exif_orientation).toBe(1);
  });
});

describe("podcast endpoints", () => {
  const ID = "pod_0123456789abcdef";
  const body = (over: Record<string, unknown> = {}) => ({
    id: ID,
    status: "ready",
    title: "T",
    language: "en",
    hosts: 3,
    minutes: 5,
    voices: { presenter: "en-maya", expert: "en-daniel", student: "en-eli" },
    turns: [{ index: 0, speaker: "presenter", text: "Hi there everyone.", audio_url: null, duration_ms: null }],
    audio: { status: "none", url: null, duration_ms: null, error: null },
    word_count: 3,
    error: null,
    created_at: 1,
    updated_at: 2,
    ...over,
  });

  it("creates a podcast and returns only the id", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(202, { id: ID, status: "generating" }));
    await expect(api.createPodcast({ notes: "n", hosts: 2, minutes: 3 })).resolves.toEqual({ id: ID });
    const [url, init] = fetchImpl.mock.calls[0] as [string, RequestInit];
    expect(url).toBe("/api/v1/podcasts");
    expect(JSON.parse(String(init.body))).toEqual({ notes: "n", hosts: 2, minutes: 3 });
  });

  it("reads a podcast with its turns, voices and audio", async () => {
    const { api } = clientWith(() => jsonResponse(200, body()));
    const p = await api.getPodcast(ID);
    expect(p.turns[0]?.speaker).toBe("presenter");
    expect(p.voices.student).toBe("en-eli");
    expect(p.audio.status).toBe("none");
  });

  it("refuses a malformed podcast id before any request is made", async () => {
    const { api, fetchImpl } = clientWith(() => jsonResponse(200, body()));
    await expect(api.getPodcast("../etc/passwd")).rejects.toMatchObject({ code: "bad_response" });
    await expect(api.deletePodcast("pod_XYZ")).rejects.toMatchObject({ code: "bad_response" });
    expect(fetchImpl).not.toHaveBeenCalled();
  });

  it("rejects answers of the wrong shape", async () => {
    for (const wrong of [body({ hosts: 4 }), body({ status: "odd" }), body({ turns: [{ index: 0, speaker: "dj", text: "x", audio_url: null, duration_ms: null }] }), body({ audio: { status: "x" } }), []]) {
      const { api } = clientWith(() => jsonResponse(200, wrong));
      await expect(api.getPodcast(ID)).rejects.toMatchObject({ code: "bad_response" });
    }
  });

  it("saves a script with PUT and changes voices with PUT", async () => {
    const calls: Array<[string, RequestInit]> = [];
    const { api } = clientWith((url, init) => {
      calls.push([url, init ?? {}]);
      return url.endsWith("/voices") ? jsonResponse(200, { id: ID, voices: { presenter: "en-eli", expert: "en-daniel" } }) : jsonResponse(200, body());
    });
    await api.savePodcastScript(ID, { title: "T", language: "en", turns: [{ speaker: "presenter", text: "Hi" }] });
    await expect(api.setPodcastVoices(ID, { presenter: "en-eli" })).resolves.toEqual({ presenter: "en-eli", expert: "en-daniel" });
    expect(calls.map(([u, i]) => `${i.method} ${u}`)).toEqual([`PUT /api/v1/podcasts/${ID}/script`, `PUT /api/v1/podcasts/${ID}/voices`]);
  });

  it("starts and cancels voicing, cancels writing and deletes", async () => {
    const calls: string[] = [];
    const { api } = clientWith((url, init) => {
      calls.push(`${init?.method} ${url}`);
      return new Response(null, { status: init?.method === "DELETE" ? 204 : 202 });
    });
    await api.renderPodcast(ID);
    await api.cancelPodcastRender(ID);
    await api.cancelPodcast(ID);
    await api.deletePodcast(ID);
    expect(calls).toEqual([`POST /api/v1/podcasts/${ID}/render`, `POST /api/v1/podcasts/${ID}/render/cancel`, `POST /api/v1/podcasts/${ID}/cancel`, `DELETE /api/v1/podcasts/${ID}`]);
  });

  it("lists podcasts and carries the server's refusal message", async () => {
    const { api } = clientWith(() => jsonResponse(200, { podcasts: [{ id: ID, status: "ready", title: "T", language: "en", hosts: 2, minutes: 4, turn_count: 7, created_at: 5 }] }));
    expect((await api.listPodcasts())[0]?.turn_count).toBe(7);
    const refused = clientWith(() => jsonResponse(422, { error: { code: "invalid_script", message: "the presenter must speak first", retryable: false } }));
    await expect(refused.api.savePodcastScript(ID, { title: "", language: "en", turns: [] })).rejects.toMatchObject({ status: 422, code: "invalid_script", message: "the presenter must speak first" });
  });
});
