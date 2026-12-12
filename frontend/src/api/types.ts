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
  /** Voice persona id; "" for a lesson from a server that predates voices. */
  voice: string;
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
  /** A voice id from GET /voices that speaks the language; omitted = the language's default. */
  voice?: string;
}

/** One entry of the voice library (API_SPECIFICATION.md, GET /voices). */
export interface VoiceInfo {
  id: string;
  name: string;
  /** What the voice speaks: "en" or "hi" (Hinglish lessons use the Hindi voices). */
  language: string;
  description: string;
  /** False when this server cannot speak it (no speech model, or Hindi without espeak-ng). */
  available: boolean;
}

export interface VoiceList {
  voices: VoiceInfo[];
  default_voice: Record<string, string>;
}

export interface VoicePreview {
  voice: string;
  audio_url: string;
  duration_ms: number;
}

export interface CreatedLesson {
  id: string;
  status: "generating";
}

/** The terminal events of the SSE stream, as named in the specification. */
export const TERMINAL_EVENTS = ["lesson.completed", "lesson.failed", "lesson.cancelled"] as const;
export type TerminalEvent = (typeof TERMINAL_EVENTS)[number];

// ---- Tutor (API_SPECIFICATION.md, section 2b) ------------------------------------------------

export type TutorStateName =
  | "idle"
  | "generating"
  | "playing"
  | "buffering"
  | "interrupted"
  | "answering"
  | "answer_playing"
  | "completed"
  | "failed";
export type AnswerStyle = "free" | "simpler" | "deeper" | "example" | "quiz";
export type AnswerStatus = "pending" | "ready" | "failed" | "cancelled";

export interface TutorPosition {
  segment_index: number;
  offset_ms: number;
}

export interface TutorAnswer {
  id: number;
  question: string;
  style: string;
  status: AnswerStatus;
  /** Where the student was interrupted; null for a question asked after the lesson. */
  about: TutorPosition | null;
  /** What is shown (may hold LaTeX). Empty until the answer is ready. */
  display_text: string;
  /** What is voiced: plain words. */
  spoken_text: string;
  audio_url: string | null;
  duration_ms: number;
  error: string | null;
}

export interface TutorSnapshot {
  state: TutorStateName;
  current_segment: number;
  segments_ready: number;
  generation_finished: boolean;
  generation_failed: boolean;
  resume_point: TutorPosition | null;
  /** The id of the answer being made, or null. */
  active_answer: number | null;
  answers: TutorAnswer[];
  /** Only in the reply to resume: exactly where to continue. */
  resume_at: TutorPosition | null;
}

/** Longest question the server accepts, in bytes of UTF-8 (a Hindi letter is 3 bytes). */
export const MAX_QUESTION_BYTES = 2000;

/** Largest photo the server accepts (API_SPECIFICATION.md, section 2c). */
export const MAX_PHOTO_BYTES = 8 * 1024 * 1024;

export interface ImageInfo {
  id: string;
  width: number;
  height: number;
  /** 1..8; the stored file no longer carries it, so it is passed back when reading the photo. */
  exif_orientation: number;
}

export type OcrKind = "text" | "heading" | "math" | "code" | "list";

export interface OcrBlock {
  kind: OcrKind;
  text: string;
  /** The reader's own estimate (0..1), not a calibrated probability. */
  confidence: number;
  /** True for low confidence, anything the reader was unsure of, and every equation. */
  needs_review: boolean;
}

export interface OcrResult {
  image: string;
  engine: string;
  needs_review_count: number;
  blocks: OcrBlock[];
}

export interface SpeechInput {
  available: boolean;
  /** Languages the server can transcribe: "en", "hi". */
  languages: string[];
}

export interface Transcript {
  text: string;
  language: string;
  duration_ms: number;
}

// ---- Podcast studio (API_SPECIFICATION.md, section 2d) ---------------------------------------

export type HostRole = "presenter" | "expert" | "student";
export const HOST_ROLES: readonly HostRole[] = ["presenter", "expert", "student"];
export type PodcastStatus = "generating" | "ready" | "failed" | "cancelled";
export type RenderStatus = "none" | "rendering" | "done" | "failed" | "cancelled";

export interface PodcastTurn {
  index: number;
  speaker: HostRole;
  text: string;
  /** null until this turn has been voiced. */
  audio_url: string | null;
  duration_ms: number | null;
}

export interface PodcastAudio {
  status: RenderStatus;
  /** The finished episode (only when status is "done"). */
  url: string | null;
  duration_ms: number | null;
  error: LessonError | null;
}

/** A voice id for each host that is in the episode ("student" only in 3-host episodes). */
export type PodcastVoices = Partial<Record<HostRole, string>>;

export interface Podcast {
  id: string;
  status: PodcastStatus;
  title: string;
  language: string;
  hosts: 2 | 3;
  minutes: number;
  voices: PodcastVoices;
  turns: PodcastTurn[];
  audio: PodcastAudio;
  word_count: number;
  error: LessonError | null;
  created_at: number;
  updated_at: number;
}

export interface PodcastSummary {
  id: string;
  status: PodcastStatus;
  title: string;
  language: string;
  hosts: 2 | 3;
  minutes: number;
  turn_count: number;
  created_at: number;
}

export interface CreatePodcastRequest {
  notes: string;
  language?: "en" | "hi";
  hosts?: 2 | 3;
  minutes?: number;
  /** Only the hosts to choose a voice for; the rest get the default for their role. */
  voices?: PodcastVoices;
}

export interface PodcastScriptInput {
  title: string;
  language: string;
  turns: Array<{ speaker: HostRole; text: string }>;
}

/** Limits of the podcast request (API_SPECIFICATION.md). */
export const MIN_PODCAST_MINUTES = 1;
export const MAX_PODCAST_MINUTES = 30;
/** The pause the server puts between two turns; used to follow the speaker while the episode plays. */
export const PODCAST_PAUSE_MS = 400;
