import { describe, expect, it, vi } from "vitest";
import { jsonResponse, lesson, segment, HASH } from "../test/fakes";
import { ApiError, createApiClient } from "./client";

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
