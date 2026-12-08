import { memo, useEffect, useState } from "react";
import { ApiError, type ApiClient } from "../api/client";
import type { LessonStatus, Segment } from "../api/types";
import type { Connection } from "../lesson/lessonState";
import { useLesson, type EventSourceFactory } from "../lesson/useLesson";
import { PlayerBar } from "../player/PlayerBar";
import { usePlaybackMemory } from "../player/usePlaybackMemory";
import { usePlayer, type AudioFactory } from "../player/usePlayer";
import { RichText } from "../rich/RichText";
import type { LessonStore } from "../storage/store";

const STATUS_TEXT: Record<LessonStatus, string> = {
  generating: "Preparing your lesson…",
  completed: "Lesson ready",
  failed: "The lesson could not be made",
  cancelled: "Stopped",
};

const KIND_TEXT: Record<string, string> = {
  introduction: "Introduction",
  concept: "Idea",
  equation_walkthrough: "Equation",
  worked_example: "Worked example",
  recap: "Recap",
  quiz: "Quick check",
};

const NO_SEGMENTS: Segment[] = [];

const kindLabel = (kind: string): string =>
  KIND_TEXT[kind] ?? kind.replace(/_/g, " ").replace(/^./, (c) => c.toUpperCase());

function connectionHint(connection: Connection, status: LessonStatus): string | null {
  if (status !== "generating") return null;
  if (connection === "reconnecting") return "Connection lost. Reconnecting…";
  if (connection === "closed") return "Live updates stopped. Reload the page to continue.";
  return null;
}

const SegmentCard = memo(function SegmentCard({
  segment,
  total,
  current,
  onPlay,
}: {
  segment: Segment;
  total: number | null;
  current: boolean;
  onPlay: (index: number) => void;
}) {
  return (
    <article
      className={`card segment${current ? " segment-current" : ""}`}
      aria-label={`Part ${segment.index + 1}: ${kindLabel(segment.kind)}`}
      aria-current={current ? "true" : undefined}
    >
      <header>
        <span className="chip">{kindLabel(segment.kind)}</span>
        <span className="muted">
          Part {segment.index + 1}
          {total !== null ? ` of ${total}` : ""}
        </span>
      </header>
      <RichText text={segment.display_text} />
      <details>
        <summary>What is said aloud</summary>
        <p className="narration">{segment.spoken_text}</p>
      </details>
      {segment.audio_url === null ? (
        <p className="muted">No audio for this part (text only).</p>
      ) : (
        <button className="link-button" onClick={() => onPlay(segment.index)}>
          Play from here
        </button>
      )}
    </article>
  );
});

export interface LessonPageProps {
  api: ApiClient;
  lessonId: string;
  onNew: () => void;
  createEventSource?: EventSourceFactory;
  createAudio?: AudioFactory;
  /** What the browser remembers (recent lessons, playback position). */
  store: LessonStore;
}

export function LessonPage({ api, lessonId, onNew, createEventSource, createAudio, store }: LessonPageProps) {
  const { lesson, connection, loadError, notFound } = useLesson(api, lessonId, createEventSource);
  const segments = lesson?.segments ?? NO_SEGMENTS;
  const { state: player, controller } = usePlayer(api, segments, lesson !== null && lesson.status !== "generating", createAudio);
  const { saved } = usePlaybackMemory(store, lessonId, lesson === null ? null : lesson.title, player);
  const resume =
    saved !== null && segments.some((s) => s.index === saved.part && api.audioUrl(s.audio_url) !== null)
      ? { part: saved.part, seconds: saved.seconds }
      : null;
  // A lesson the server no longer has must not stay in "recent lessons".
  useEffect(() => {
    if (notFound) void store.removeLesson(lessonId);
  }, [notFound, store, lessonId]);
  const [stopping, setStopping] = useState(false);
  const [stopError, setStopError] = useState<string | null>(null);

  async function stop() {
    setStopping(true);
    setStopError(null);
    try {
      await api.cancelLesson(lessonId);
    } catch (e) {
      // 409 means it just finished: the stream will say so. Anything else is worth showing.
      if (!(e instanceof ApiError && e.status === 409)) setStopError("Could not stop the lesson. Please try again.");
      setStopping(false);
    }
  }

  if (loadError !== null) {
    return (
      <section className="card" role="alert">
        <h1>Lesson not available</h1>
        <p>{loadError}</p>
        <button className="primary" onClick={onNew}>
          Make a new lesson
        </button>
      </section>
    );
  }
  if (lesson === null) {
    return (
      <section className="card" aria-busy="true">
        <p>Loading…</p>
      </section>
    );
  }

  const generating = lesson.status === "generating";
  const total = generating ? null : lesson.segments.length;
  const hint = connectionHint(connection, lesson.status);

  return (
    <section className="lesson">
      <header className="lesson-header">
        <h1>{lesson.title !== "" ? lesson.title : "Your lesson"}</h1>
        <p className={`status status-${lesson.status}`} role="status" aria-label="Lesson status" aria-live="polite">
          {STATUS_TEXT[lesson.status]}
          {generating && ` (${lesson.segments.length} ${lesson.segments.length === 1 ? "part" : "parts"} so far)`}
        </p>
        {hint !== null && <p className="muted">{hint}</p>}
        {lesson.status === "failed" && lesson.error !== null && (
          <p role="alert" className="error">
            {lesson.error.message}
          </p>
        )}
        <div className="row">
          {generating && (
            <button onClick={() => void stop()} disabled={stopping}>
              {stopping ? "Stopping…" : "Stop"}
            </button>
          )}
          {!generating && (
            <button className="primary" onClick={onNew}>
              Make another lesson
            </button>
          )}
        </div>
        {stopError !== null && (
          <p role="alert" className="error">
            {stopError}
          </p>
        )}
      </header>

      {lesson.segments.map((segment) => (
        <SegmentCard
          key={segment.index}
          segment={segment}
          total={total}
          current={player.currentIndex === segment.index}
          onPlay={(index) => controller.start(index)}
        />
      ))}
      <PlayerBar state={player} controller={controller} partCount={total} resume={resume} />
    </section>
  );
}
