import type { Lesson, LessonError, LessonStatus, Segment } from "../api/types";

/** What the screen needs to know about one lesson, built from GET + the event stream. */
export interface LessonView {
  id: string;
  status: LessonStatus;
  title: string;
  language: string;
  level: string;
  error: LessonError | null;
  /** Ordered by index, one per index (replays and reconnects never duplicate). */
  segments: Segment[];
}

export type Connection = "idle" | "connecting" | "open" | "reconnecting" | "closed";

export interface LessonState {
  lesson: LessonView | null;
  connection: Connection;
  /** Set when loading failed (e.g. 404) before any lesson was known. */
  loadError: string | null;
  /** The server said 404: the lesson is gone (or never existed). */
  notFound: boolean;
}

export const initialLessonState: LessonState = { lesson: null, connection: "idle", loadError: null, notFound: false };

export type LessonAction =
  | { type: "snapshot"; lesson: Lesson }
  | { type: "load-failed"; message: string; notFound?: boolean }
  | { type: "connection"; connection: Connection }
  | { type: "event"; name: string; data: unknown };

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function isSegment(value: unknown): value is Segment {
  return (
    isObject(value) &&
    typeof value["index"] === "number" &&
    typeof value["kind"] === "string" &&
    typeof value["display_text"] === "string" &&
    typeof value["spoken_text"] === "string" &&
    (typeof value["audio_url"] === "string" || value["audio_url"] === null) &&
    typeof value["duration_ms"] === "number"
  );
}

/** Insert or replace by index and keep the list sorted. */
export function mergeSegment(segments: readonly Segment[], segment: Segment): Segment[] {
  const without = segments.filter((s) => s.index !== segment.index);
  without.push(segment);
  return without.sort((a, b) => a.index - b.index);
}

function toView(lesson: Lesson): LessonView {
  const { id, status, title, language, level, error, segments } = lesson;
  return { id, status, title, language, level, error, segments: [...segments] };
}

/** A finished lesson never goes back to "generating" because of a late or replayed event. */
function isFinished(status: LessonStatus): boolean {
  return status !== "generating";
}

export function lessonReducer(state: LessonState, action: LessonAction): LessonState {
  switch (action.type) {
    case "snapshot": {
      const incoming = toView(action.lesson);
      // Events that arrived before the GET answered must not be lost.
      const merged = (state.lesson?.id === incoming.id ? state.lesson.segments : []).reduce(
        mergeSegment,
        incoming.segments,
      );
      return { ...state, loadError: null, lesson: { ...incoming, segments: merged } };
    }
    case "load-failed":
      return { ...state, loadError: action.message, notFound: action.notFound === true, connection: "closed" };
    case "connection":
      return { ...state, connection: action.connection };
    case "event": {
      const lesson = state.lesson;
      if (!lesson) return state;
      const { name, data } = action;
      if (name === "lesson.title" && isObject(data) && typeof data["title"] === "string") {
        return { ...state, lesson: { ...lesson, title: data["title"] } };
      }
      if (name === "segment.ready" && isSegment(data)) {
        return { ...state, lesson: { ...lesson, segments: mergeSegment(lesson.segments, data) } };
      }
      if (name === "lesson.completed" && !isFinished(lesson.status)) {
        return { ...state, lesson: { ...lesson, status: "completed" } };
      }
      if (name === "lesson.cancelled" && !isFinished(lesson.status)) {
        return { ...state, lesson: { ...lesson, status: "cancelled" } };
      }
      if (name === "lesson.failed" && !isFinished(lesson.status)) {
        const error = isObject(data) ? data["error"] : null;
        const parsed =
          isObject(error) && typeof error["code"] === "string" && typeof error["message"] === "string"
            ? { code: error["code"], message: error["message"] }
            : { code: "unknown", message: "the lesson failed" };
        return { ...state, lesson: { ...lesson, status: "failed", error: parsed } };
      }
      return state;  // unknown event names are ignored (forward compatible)
    }
  }
}
