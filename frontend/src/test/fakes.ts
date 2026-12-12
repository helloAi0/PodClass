import type { Lesson, Segment } from "../api/types";
import type { EventSourceLike } from "../lesson/useLesson";

export const HASH = "a".repeat(64);

export function segment(index: number, over: Partial<Segment> = {}): Segment {
  return {
    index,
    kind: "introduction",
    display_text: `Segment ${index}`,
    spoken_text: `Spoken ${index}`,
    audio_url: `/api/v1/audio/${HASH}.wav`,
    duration_ms: 1000,
    ...over,
  };
}

export function lesson(over: Partial<Lesson> = {}): Lesson {
  return {
    id: "lsn_0123456789abcdef",
    status: "generating",
    title: "",
    language: "en",
    level: "school",
    voice: "",
    error: null,
    created_at: 1,
    updated_at: 1,
    segments: [],
    ...over,
  };
}

/** A scripted EventSource: tests call emit()/open()/fail() to play the server's part. */
export class FakeEventSource implements EventSourceLike {
  static instances: FakeEventSource[] = [];
  readyState = 0;
  onopen: ((event: Event) => void) | null = null;
  onerror: ((event: Event) => void) | null = null;
  closed = false;
  private listeners = new Map<string, Array<(event: MessageEvent<string>) => void>>();

  constructor(readonly url: string) {
    FakeEventSource.instances.push(this);
  }
  addEventListener(name: string, listener: (event: MessageEvent<string>) => void): void {
    this.listeners.set(name, [...(this.listeners.get(name) ?? []), listener]);
  }
  close(): void {
    this.closed = true;
    this.readyState = 2;
  }
  open(): void {
    this.readyState = 1;
    this.onopen?.(new Event("open"));
  }
  fail(permanently = false): void {
    this.readyState = permanently ? 2 : 0;
    this.onerror?.(new Event("error"));
  }
  emit(name: string, data: unknown, raw?: string): void {
    const event = new MessageEvent<string>(name, { data: raw ?? JSON.stringify(data) });
    for (const listener of this.listeners.get(name) ?? []) listener(event);
  }
}

export function jsonResponse(status: number, body: unknown): Response {
  return new Response(JSON.stringify(body), { status, headers: { "Content-Type": "application/json" } });
}

import type { TutorAnswer, TutorSnapshot } from "../api/types";

export function tutorSnapshot(over: Partial<TutorSnapshot> = {}): TutorSnapshot {
  return {
    state: "playing",
    current_segment: 0,
    segments_ready: 2,
    generation_finished: true,
    generation_failed: false,
    resume_point: null,
    active_answer: null,
    answers: [],
    resume_at: null,
    ...over,
  };
}

export function tutorAnswer(over: Partial<TutorAnswer> = {}): TutorAnswer {
  return {
    id: 1,
    question: "Why?",
    style: "free",
    status: "ready",
    about: { segment_index: 0, offset_ms: 1500 },
    display_text: "Because the slope points uphill.",
    spoken_text: "Because the slope points uphill.",
    audio_url: `/api/v1/audio/${"b".repeat(64)}.wav`,
    duration_ms: 3000,
    error: null,
    ...over,
  };
}

import type { Podcast, PodcastTurn } from "../api/types";

export const POD_ID = "pod_0123456789abcdef";

export function podTurn(index: number, over: Partial<PodcastTurn> = {}): PodcastTurn {
  const speakers = ["presenter", "student", "expert", "student", "expert", "presenter"] as const;
  return {
    index,
    speaker: speakers[index % speakers.length] ?? "presenter",
    text: `Words of turn ${index}.`,
    audio_url: null,
    duration_ms: null,
    ...over,
  };
}

/** A ready 3-host podcast of six turns that has not been voiced. */
export function podcast(over: Partial<Podcast> = {}): Podcast {
  return {
    id: POD_ID,
    status: "ready",
    title: "How a battery works",
    language: "en",
    hosts: 3,
    minutes: 5,
    voices: { presenter: "en-maya", expert: "en-daniel", student: "en-eli" },
    turns: [0, 1, 2, 3, 4, 5].map((i) => podTurn(i)),
    audio: { status: "none", url: null, duration_ms: null, error: null },
    word_count: 120,
    error: null,
    created_at: 1,
    updated_at: 1,
    ...over,
  };
}

/** The same podcast after it was voiced: every turn 2 s long, the episode 12 s + 5 pauses. */
export function voicedPodcast(over: Partial<Podcast> = {}): Podcast {
  const turns = [0, 1, 2, 3, 4, 5].map((i) => podTurn(i, { audio_url: `/api/v1/audio/${"c".repeat(64)}.wav`, duration_ms: 2000 }));
  return podcast({
    turns,
    audio: { status: "done", url: `/api/v1/audio/${"d".repeat(64)}.wav`, duration_ms: 14000, error: null },
    ...over,
  });
}
