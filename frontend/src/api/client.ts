import type {
  CreateLessonRequest,
  CreatedLesson,
  Lesson,
  LessonError,
  LessonStatus,
  LessonSummary,
  Segment,
} from "./types";

/** Every failure of the API layer: HTTP errors (status > 0), network and shape errors (status 0). */
export class ApiError extends Error {
  constructor(
    readonly status: number,
    readonly code: string,
    message: string,
    readonly retryable: boolean,
    readonly requestId: string | null = null,
  ) {
    super(message);
    this.name = "ApiError";
  }
}

const AUDIO_PATH = /^\/api\/v1\/audio\/[0-9a-f]{64}\.wav$/;
const STATUSES: readonly string[] = ["generating", "completed", "failed", "cancelled"];

type Json = Record<string, unknown>;

function isObject(value: unknown): value is Json {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function bad(what: string): never {
  throw new ApiError(0, "bad_response", `the server sent an unexpected ${what}`, false);
}

export function parseSegment(value: unknown): Segment {
  if (!isObject(value)) bad("segment");
  const { index, kind, display_text, spoken_text, audio_url, duration_ms } = value;
  if (
    typeof index !== "number" ||
    typeof kind !== "string" ||
    typeof display_text !== "string" ||
    typeof spoken_text !== "string" ||
    !(typeof audio_url === "string" || audio_url === null) ||
    typeof duration_ms !== "number"
  ) {
    bad("segment");
  }
  return { index, kind, display_text, spoken_text, audio_url, duration_ms };
}

function parseStatus(value: unknown): LessonStatus {
  if (typeof value !== "string" || !STATUSES.includes(value)) bad("lesson status");
  return value as LessonStatus;
}

function parseLessonError(value: unknown): LessonError | null {
  if (value === null || value === undefined) return null;
  if (!isObject(value) || typeof value["code"] !== "string" || typeof value["message"] !== "string") {
    bad("lesson error");
  }
  return { code: value["code"], message: value["message"] };
}

export function parseLesson(value: unknown): Lesson {
  if (!isObject(value)) bad("lesson");
  const { id, title, language, level, created_at, updated_at, segments } = value;
  if (
    typeof id !== "string" ||
    typeof title !== "string" ||
    typeof language !== "string" ||
    typeof level !== "string" ||
    typeof created_at !== "number" ||
    typeof updated_at !== "number" ||
    !Array.isArray(segments)
  ) {
    bad("lesson");
  }
  return {
    id,
    status: parseStatus(value["status"]),
    title,
    language,
    level,
    error: parseLessonError(value["error"]),
    created_at,
    updated_at,
    segments: segments.map(parseSegment),
  };
}

function parseSummary(value: unknown): LessonSummary {
  if (!isObject(value)) bad("lesson summary");
  const { id, title, language, level, created_at, segment_count } = value;
  if (
    typeof id !== "string" ||
    typeof title !== "string" ||
    typeof language !== "string" ||
    typeof level !== "string" ||
    typeof created_at !== "number" ||
    typeof segment_count !== "number"
  ) {
    bad("lesson summary");
  }
  return { id, status: parseStatus(value["status"]), title, language, level, created_at, segment_count };
}

export interface ApiClientOptions {
  /** "" (default) = same origin; Vite proxies /api in development. */
  baseUrl?: string;
  fetchImpl?: typeof fetch;
}

export interface ApiClient {
  createLesson(request: CreateLessonRequest, signal?: AbortSignal): Promise<CreatedLesson>;
  getLesson(id: string, signal?: AbortSignal): Promise<Lesson>;
  listLessons(limit?: number, offset?: number, signal?: AbortSignal): Promise<LessonSummary[]>;
  cancelLesson(id: string, signal?: AbortSignal): Promise<void>;
  /** URL of the SSE stream (EventSource cannot send headers, so this is a plain URL). */
  eventsUrl(id: string): string;
  /**
   * URL to play for a segment's `audio_url`, or null if it is not one of ours. The server's
   * text is data: only /api/v1/audio/<64 hex>.wav is ever handed to an <audio> element.
   */
  audioUrl(path: string | null): string | null;
}

export function createApiClient(options: ApiClientOptions = {}): ApiClient {
  const base = (options.baseUrl ?? "").replace(/\/+$/, "");
  const doFetch = options.fetchImpl ?? ((input, init) => fetch(input, init));

  async function request(path: string, init: RequestInit): Promise<unknown> {
    let response: Response;
    try {
      response = await doFetch(base + path, init);
    } catch (cause) {
      if (cause instanceof DOMException && cause.name === "AbortError") throw cause;
      throw new ApiError(0, "network", "cannot reach the PodClass server", true);
    }
    const text = await response.text();
    let body: unknown = null;
    if (text.length > 0) {
      try {
        body = JSON.parse(text);
      } catch {
        body = null;
      }
    }
    if (!response.ok) {
      const envelope = isObject(body) && isObject(body["error"]) ? body["error"] : null;
      throw new ApiError(
        response.status,
        typeof envelope?.["code"] === "string" ? envelope["code"] : "http_error",
        typeof envelope?.["message"] === "string" ? envelope["message"] : `HTTP ${response.status}`,
        typeof envelope?.["retryable"] === "boolean" ? envelope["retryable"] : response.status >= 500,
        typeof envelope?.["request_id"] === "string" ? envelope["request_id"] : null,
      );
    }
    return body;
  }

  const json = (body: unknown): RequestInit => ({
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });

  return {
    async createLesson(req, signal) {
      const body = await request("/api/v1/lessons", { ...json(req), ...(signal ? { signal } : {}) });
      if (!isObject(body) || typeof body["id"] !== "string") bad("create response");
      return { id: body["id"], status: "generating" };
    },
    async getLesson(id, signal) {
      return parseLesson(await request(`/api/v1/lessons/${encodeURIComponent(id)}`, signal ? { signal } : {}));
    },
    async listLessons(limit = 20, offset = 0, signal) {
      const body = await request(
        `/api/v1/lessons?limit=${limit}&offset=${offset}`,
        signal ? { signal } : {},
      );
      if (!isObject(body) || !Array.isArray(body["lessons"])) bad("lesson list");
      return body["lessons"].map(parseSummary);
    },
    async cancelLesson(id, signal) {
      await request(`/api/v1/lessons/${encodeURIComponent(id)}/cancel`, {
        method: "POST",
        ...(signal ? { signal } : {}),
      });
    },
    eventsUrl: (id) => `${base}/api/v1/lessons/${encodeURIComponent(id)}/events`,
    audioUrl: (path) => (path !== null && AUDIO_PATH.test(path) ? base + path : null),
  };
}
