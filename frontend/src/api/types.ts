// Types of API_SPECIFICATION.md. Hand-written on purpose: the contract is small, and the
// parsers in client.ts check every response against these shapes at run time.

export type LessonStatus = "generating" | "completed" | "failed" | "cancelled";
export type Language = "en" | "hi" | "hinglish";
export type Level = "school" | "undergraduate" | "postgraduate";

export interface Segment {
  index: number;
  kind: string;
  /** Shown on screen; may contain LaTeX or code. */
  display_text: string;
  /** What was voiced: plain words only. */
  spoken_text: string;
  /** null when no voice exists for the lesson's language (text-only lesson). */
  audio_url: string | null;
  duration_ms: number;
}

export interface LessonError {
  code: string;
  message: string;
}

export interface Lesson {
  id: string;
  status: LessonStatus;
  title: string;
  language: string;
  level: string;
  error: LessonError | null;
  created_at: number;
  updated_at: number;
  segments: Segment[];
}

export interface LessonSummary {
  id: string;
  status: LessonStatus;
  title: string;
  language: string;
  level: string;
  created_at: number;
  segment_count: number;
}

export interface CreateLessonRequest {
  notes: string;
  language?: Language;
  level?: Level;
}

export interface CreatedLesson {
  id: string;
  status: "generating";
}

/** The terminal events of the SSE stream, as named in the specification. */
export const TERMINAL_EVENTS = ["lesson.completed", "lesson.failed", "lesson.cancelled"] as const;
export type TerminalEvent = (typeof TERMINAL_EVENTS)[number];
