import type {
  ImageInfo,
  OcrBlock,
  OcrKind,
  OcrResult,
  CreateLessonRequest,
  CreatedLesson,
  SpeechInput,
  Transcript,
  Language,
  Lesson,
  LessonError,
  LessonStatus,
  LessonSummary,
  Segment,
  TutorAnswer,
  TutorPosition,
  TutorSnapshot,
  TutorStateName,
  AnswerStyle,
  VoiceInfo,
  VoiceList,
  VoicePreview,
  HostRole,
  Podcast,
  PodcastAudio,
  PodcastScriptInput,
  PodcastStatus,
  PodcastSummary,
  PodcastTurn,
  PodcastVoices,
  RenderStatus,
  CreatePodcastRequest,
} from "./types";
import { HOST_ROLES } from "./types";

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
const PODCAST_ID = /^pod_[0-9a-f]{16}$/;
const PODCAST_STATUSES: readonly string[] = ["generating", "ready", "failed", "cancelled"];
const RENDER_STATUSES: readonly string[] = ["none", "rendering", "done", "failed", "cancelled"];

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

export function parseSpeechInput(value: unknown): SpeechInput {
  if (!isObject(value) || typeof value["available"] !== "boolean" || !Array.isArray(value["languages"])) bad("speech input");
  return { available: value["available"], languages: value["languages"].filter((l): l is string => typeof l === "string") };
}

export function parseTranscript(value: unknown): Transcript {
  if (!isObject(value) || typeof value["text"] !== "string" || typeof value["language"] !== "string") bad("transcript");
  const ms = value["duration_ms"];
  return { text: value["text"], language: value["language"], duration_ms: typeof ms === "number" ? ms : 0 };
}

const IMAGE_ID = /^img_[0-9a-f]{16}$/;
const OCR_KINDS: readonly string[] = ["text", "heading", "math", "code", "list"];

export function parseImageInfo(value: unknown): ImageInfo {
  if (
    !isObject(value) ||
    typeof value["id"] !== "string" ||
    !IMAGE_ID.test(value["id"]) ||
    typeof value["width"] !== "number" ||
    typeof value["height"] !== "number"
  ) {
    bad("image upload");
  }
  const o = value["exif_orientation"];
  return {
    id: value["id"],
    width: value["width"],
    height: value["height"],
    exif_orientation: typeof o === "number" && Number.isInteger(o) && o >= 1 && o <= 8 ? o : 1,
  };
}

export function parseOcr(value: unknown): OcrResult {
  if (
    !isObject(value) ||
    typeof value["image"] !== "string" ||
    typeof value["engine"] !== "string" ||
    !Array.isArray(value["blocks"])
  ) {
    bad("text reading");
  }
  const blocks: OcrBlock[] = value["blocks"].map((b: unknown) => {
    if (!isObject(b) || typeof b["text"] !== "string" || typeof b["kind"] !== "string") bad("text block");
    const kind = (OCR_KINDS.includes(b["kind"]) ? b["kind"] : "text") as OcrKind;
    const c = b["confidence"];
    // Anything unflagged by the server stays unflagged; a missing confidence is shown as unknown (0), never as high.
    return {
      kind,
      text: b["text"],
      confidence: typeof c === "number" && c >= 0 && c <= 1 ? c : 0,
      needs_review: b["needs_review"] === true || kind === "math" || typeof b["needs_review"] !== "boolean",
    };
  });
  return {
    image: value["image"],
    engine: value["engine"],
    needs_review_count: blocks.filter((b) => b.needs_review).length,
    blocks,
  };
}

export function parseVoices(value: unknown): VoiceList {
  if (!isObject(value) || !Array.isArray(value["voices"]) || !isObject(value["default_voice"])) bad("voice list");
  const voices: VoiceInfo[] = value["voices"].map((v: unknown) => {
    if (
      !isObject(v) ||
      typeof v["id"] !== "string" ||
      typeof v["name"] !== "string" ||
      typeof v["language"] !== "string" ||
      typeof v["description"] !== "string" ||
      typeof v["available"] !== "boolean"
    ) {
      bad("voice");
    }
    return { id: v["id"], name: v["name"], language: v["language"], description: v["description"], available: v["available"] };
  });
  const defaults: Record<string, string> = {};
  for (const [language, id] of Object.entries(value["default_voice"])) {
    if (typeof id === "string") defaults[language] = id;
  }
  return { voices, default_voice: defaults };
}

export function parseVoicePreview(value: unknown): VoicePreview {
  if (
    !isObject(value) ||
    typeof value["voice"] !== "string" ||
    typeof value["audio_url"] !== "string" ||
    typeof value["duration_ms"] !== "number"
  ) {
    bad("voice preview");
  }
  return { voice: value["voice"], audio_url: value["audio_url"], duration_ms: value["duration_ms"] };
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
    voice: typeof value["voice"] === "string" ? value["voice"] : "", // older servers have none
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

const TUTOR_STATES: readonly string[] = [
  "idle", "generating", "playing", "buffering", "interrupted", "answering", "answer_playing", "completed", "failed",
];
const ANSWER_STATUSES: readonly string[] = ["pending", "ready", "failed", "cancelled"];

function parsePosition(value: unknown): TutorPosition | null {
  if (value === null || value === undefined) return null;
  if (!isObject(value) || typeof value["segment_index"] !== "number" || typeof value["offset_ms"] !== "number") {
    bad("tutor position");
  }
  return { segment_index: value["segment_index"], offset_ms: value["offset_ms"] };
}

function parseAnswer(value: unknown): TutorAnswer {
  if (!isObject(value)) bad("answer");
  const { id, question, style, status, display_text, spoken_text, audio_url, duration_ms, error } = value;
  if (
    typeof id !== "number" ||
    typeof question !== "string" ||
    typeof style !== "string" ||
    typeof status !== "string" ||
    !ANSWER_STATUSES.includes(status) ||
    typeof display_text !== "string" ||
    typeof spoken_text !== "string" ||
    !(typeof audio_url === "string" || audio_url === null) ||
    typeof duration_ms !== "number" ||
    !(typeof error === "string" || error === null)
  ) {
    bad("answer");
  }
  return {
    id, question, style, status: status as TutorAnswer["status"], about: parsePosition(value["about"]),
    display_text, spoken_text, audio_url, duration_ms, error,
  };
}

export function parseTutor(value: unknown): TutorSnapshot {
  if (!isObject(value)) bad("tutor state");
  const { state, current_segment, segments_ready, generation_finished, generation_failed, active_answer, answers } = value;
  if (
    typeof state !== "string" ||
    !TUTOR_STATES.includes(state) ||
    typeof current_segment !== "number" ||
    typeof segments_ready !== "number" ||
    typeof generation_finished !== "boolean" ||
    typeof generation_failed !== "boolean" ||
    !(typeof active_answer === "number" || active_answer === null) ||
    !Array.isArray(answers)
  ) {
    bad("tutor state");
  }
  return {
    state: state as TutorStateName,
    current_segment,
    segments_ready,
    generation_finished,
    generation_failed,
    resume_point: parsePosition(value["resume_point"]),
    active_answer,
    answers: answers.map(parseAnswer),
    resume_at: parsePosition(value["resume_at"]),
  };
}


function parseRole(value: unknown): HostRole {
  if (typeof value !== "string" || !(HOST_ROLES as readonly string[]).includes(value)) bad("host");
  return value as HostRole;
}

function parsePodcastTurn(value: unknown): PodcastTurn {
  if (!isObject(value)) bad("podcast turn");
  const { index, text, audio_url, duration_ms } = value;
  if (
    typeof index !== "number" ||
    typeof text !== "string" ||
    !(typeof audio_url === "string" || audio_url === null) ||
    !(typeof duration_ms === "number" || duration_ms === null)
  ) {
    bad("podcast turn");
  }
  return { index, speaker: parseRole(value["speaker"]), text, audio_url, duration_ms };
}

function parsePodcastAudio(value: unknown): PodcastAudio {
  if (!isObject(value)) bad("podcast audio");
  const { status, url, duration_ms } = value;
  if (
    typeof status !== "string" ||
    !RENDER_STATUSES.includes(status) ||
    !(typeof url === "string" || url === null) ||
    !(typeof duration_ms === "number" || duration_ms === null)
  ) {
    bad("podcast audio");
  }
  return { status: status as RenderStatus, url, duration_ms, error: parseLessonError(value["error"]) };
}

function parsePodcastVoices(value: unknown): PodcastVoices {
  if (!isObject(value)) bad("podcast voices");
  const voices: PodcastVoices = {};
  for (const role of HOST_ROLES) {
    const id = value[role];
    if (id === undefined) continue;
    if (typeof id !== "string") bad("podcast voices");
    voices[role] = id;
  }
  return voices;
}

function parsePodcastStatus(value: unknown): PodcastStatus {
  if (typeof value !== "string" || !PODCAST_STATUSES.includes(value)) bad("podcast status");
  return value as PodcastStatus;
}

function parseHosts(value: unknown): 2 | 3 {
  if (value !== 2 && value !== 3) bad("host count");
  return value;
}

export function parsePodcast(value: unknown): Podcast {
  if (!isObject(value)) bad("podcast");
  const { id, title, language, minutes, word_count, created_at, updated_at, turns } = value;
  if (
    typeof id !== "string" ||
    typeof title !== "string" ||
    typeof language !== "string" ||
    typeof minutes !== "number" ||
    typeof word_count !== "number" ||
    typeof created_at !== "number" ||
    typeof updated_at !== "number" ||
    !Array.isArray(turns)
  ) {
    bad("podcast");
  }
  return {
    id,
    status: parsePodcastStatus(value["status"]),
    title,
    language,
    hosts: parseHosts(value["hosts"]),
    minutes,
    voices: parsePodcastVoices(value["voices"]),
    turns: turns.map(parsePodcastTurn),
    audio: parsePodcastAudio(value["audio"]),
    word_count,
    error: parseLessonError(value["error"]),
    created_at,
    updated_at,
  };
}

function parsePodcastSummary(value: unknown): PodcastSummary {
  if (!isObject(value)) bad("podcast list entry");
  const { id, title, language, minutes, turn_count, created_at } = value;
  if (
    typeof id !== "string" ||
    typeof title !== "string" ||
    typeof language !== "string" ||
    typeof minutes !== "number" ||
    typeof turn_count !== "number" ||
    typeof created_at !== "number"
  ) {
    bad("podcast list entry");
  }
  return { id, status: parsePodcastStatus(value["status"]), title, language, hosts: parseHosts(value["hosts"]), minutes, turn_count, created_at };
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
  /** The voice library; `available` says what this server can really speak. */
  getVoices(signal?: AbortSignal): Promise<VoiceList>;
  /** The voice says one fixed sentence; play the returned address (see audioUrl). */
  previewVoice(id: string, signal?: AbortSignal): Promise<VoicePreview>;
  /** Current tutor state and every question and answer (poll this while an answer is being made). */
  getTutor(id: string, signal?: AbortSignal): Promise<TutorSnapshot>;
  /** The student finished listening to segment `index` (used for the end of the lesson). */
  tutorFinished(id: string, index: number, signal?: AbortSignal): Promise<TutorSnapshot>;
  /** Pauses the lesson at this exact place on the server. */
  tutorInterrupt(id: string, place: TutorPosition, signal?: AbortSignal): Promise<TutorSnapshot>;
  /** Asks a question; `question` may be empty for the quick-action styles. */
  tutorAsk(id: string, question: string, style: AnswerStyle, signal?: AbortSignal): Promise<TutorSnapshot>;
  /** Continue the lesson; the reply's `resume_at` is where. */
  tutorResume(id: string, signal?: AbortSignal): Promise<TutorSnapshot>;
  /** Does this server have speech-to-text, and for which languages? */
  getSpeechInput(signal?: AbortSignal): Promise<SpeechInput>;
  /** Turns a 16 kHz mono WAV recording into text. The student checks and edits the words before using them. */
  transcribe(recording: Blob, language?: "en" | "hi", signal?: AbortSignal): Promise<Transcript>;
  /** Sends a photo (JPEG or PNG). The server removes location and camera data and keeps only the picture. */
  uploadImage(photo: Blob, signal?: AbortSignal): Promise<ImageInfo>;
  /** Reads the text in an uploaded photo. The result is a suggestion for the student to check. */
  readImage(id: string, options?: { language?: Language; orientation?: number }, signal?: AbortSignal): Promise<OcrResult>;
  /** Removes an uploaded photo (the same answer whether or not it was still there). */
  deleteImage(id: string, signal?: AbortSignal): Promise<void>;
  /** Address of an uploaded photo for an <img>, or null when the id is not one of ours. */
  imageUrl(id: string): string | null;
  /** Starts writing a podcast script. The reply is only the id: poll getPodcast until it is "ready". */
  createPodcast(request: CreatePodcastRequest, signal?: AbortSignal): Promise<{ id: string }>;
  getPodcast(id: string, signal?: AbortSignal): Promise<Podcast>;
  listPodcasts(limit?: number, offset?: number, signal?: AbortSignal): Promise<PodcastSummary[]>;
  /** Replaces the script of a ready podcast. A script that breaks a rule is refused with every problem listed. */
  savePodcastScript(id: string, script: PodcastScriptInput, signal?: AbortSignal): Promise<Podcast>;
  /** Changes the named hosts' voices; the others keep theirs. Returns the voices now in use. */
  setPodcastVoices(id: string, voices: PodcastVoices, signal?: AbortSignal): Promise<PodcastVoices>;
  /** Voices the script and joins it into one episode. Poll getPodcast: audio.status becomes "done". */
  renderPodcast(id: string, signal?: AbortSignal): Promise<void>;
  cancelPodcastRender(id: string, signal?: AbortSignal): Promise<void>;
  /** Stops a script that is still being written. */
  cancelPodcast(id: string, signal?: AbortSignal): Promise<void>;
  deletePodcast(id: string, signal?: AbortSignal): Promise<void>;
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

  const podcastPath = (id: string): string => {
    if (!PODCAST_ID.test(id)) bad("podcast id");
    return `/api/v1/podcasts/${id}`;
  };
  const tutorPath = (id: string) => `/api/v1/lessons/${encodeURIComponent(id)}/tutor`;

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
    async getVoices(signal) {
      return parseVoices(await request("/api/v1/voices", signal ? { signal } : {}));
    },
    async previewVoice(id, signal) {
      return parseVoicePreview(
        await request(`/api/v1/voices/${encodeURIComponent(id)}/preview`, signal ? { signal } : {}),
      );
    },
    async getTutor(id, signal) {
      return parseTutor(await request(`${tutorPath(id)}`, signal ? { signal } : {}));
    },
    async tutorFinished(id, index, signal) {
      return parseTutor(await request(`${tutorPath(id)}/segment-finished`, { ...json({ index }), ...(signal ? { signal } : {}) }));
    },
    async tutorInterrupt(id, place, signal) {
      return parseTutor(await request(`${tutorPath(id)}/interrupt`, { ...json(place), ...(signal ? { signal } : {}) }));
    },
    async tutorAsk(id, question, style, signal) {
      const body = question.trim() === "" ? { style } : { question, style };
      return parseTutor(await request(`${tutorPath(id)}/questions`, { ...json(body), ...(signal ? { signal } : {}) }));
    },
    async tutorResume(id, signal) {
      return parseTutor(await request(`${tutorPath(id)}/resume`, { method: "POST", ...(signal ? { signal } : {}) }));
    },
    async getSpeechInput(signal) {
      return parseSpeechInput(await request("/api/v1/stt", signal ? { signal } : {}));
    },
    async transcribe(recording, language, signal) {
      return parseTranscript(
        await request(`/api/v1/stt${language ? `?language=${language}` : ""}`, {
          method: "POST",
          headers: { "Content-Type": "audio/wav" },
          body: recording,
          ...(signal ? { signal } : {}),
        }),
      );
    },
    async uploadImage(photo, signal) {
      return parseImageInfo(
        await request("/api/v1/images", {
          method: "POST",
          headers: { "Content-Type": photo.type },
          body: photo,
          ...(signal ? { signal } : {}),
        }),
      );
    },
    async readImage(id, options = {}, signal) {
      if (!IMAGE_ID.test(id)) bad("image id");
      const query =
        options.orientation !== undefined && options.orientation >= 1 && options.orientation <= 8
          ? `?orientation=${Math.trunc(options.orientation)}`
          : "";
      return parseOcr(
        await request(`/api/v1/images/${id}/ocr${query}`, {
          ...json(options.language !== undefined ? { language: options.language } : {}),
          ...(signal ? { signal } : {}),
        }),
      );
    },
    async deleteImage(id, signal) {
      if (!IMAGE_ID.test(id)) bad("image id");
      await request(`/api/v1/images/${id}`, { method: "DELETE", ...(signal ? { signal } : {}) });
    },
    async createPodcast(req, signal) {
      const body = await request("/api/v1/podcasts", { ...json(req), ...(signal ? { signal } : {}) });
      if (!isObject(body) || typeof body["id"] !== "string" || !PODCAST_ID.test(body["id"])) bad("create response");
      return { id: body["id"] };
    },
    async getPodcast(id, signal) {
      return parsePodcast(await request(podcastPath(id), signal ? { signal } : {}));
    },
    async listPodcasts(limit = 20, offset = 0, signal) {
      const body = await request(`/api/v1/podcasts?limit=${limit}&offset=${offset}`, signal ? { signal } : {});
      if (!isObject(body) || !Array.isArray(body["podcasts"])) bad("podcast list");
      return body["podcasts"].map(parsePodcastSummary);
    },
    async savePodcastScript(id, script, signal) {
      return parsePodcast(await request(`${podcastPath(id)}/script`, { ...json(script), method: "PUT", ...(signal ? { signal } : {}) }));
    },
    async setPodcastVoices(id, voices, signal) {
      const body = await request(`${podcastPath(id)}/voices`, { ...json(voices), method: "PUT", ...(signal ? { signal } : {}) });
      if (!isObject(body)) bad("voices response");
      return parsePodcastVoices(body["voices"]);
    },
    async renderPodcast(id, signal) {
      await request(`${podcastPath(id)}/render`, { method: "POST", ...(signal ? { signal } : {}) });
    },
    async cancelPodcastRender(id, signal) {
      await request(`${podcastPath(id)}/render/cancel`, { method: "POST", ...(signal ? { signal } : {}) });
    },
    async cancelPodcast(id, signal) {
      await request(`${podcastPath(id)}/cancel`, { method: "POST", ...(signal ? { signal } : {}) });
    },
    async deletePodcast(id, signal) {
      await request(podcastPath(id), { method: "DELETE", ...(signal ? { signal } : {}) });
    },
    imageUrl: (id) => (IMAGE_ID.test(id) ? `${base}/api/v1/images/${id}` : null),
    eventsUrl: (id) => `${base}/api/v1/lessons/${encodeURIComponent(id)}/events`,
    audioUrl: (path) => (path !== null && AUDIO_PATH.test(path) ? base + path : null),
  };
}
