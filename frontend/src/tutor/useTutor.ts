import { useCallback, useEffect, useRef, useState } from "react";
import { ApiError, type ApiClient } from "../api/client";
import type { AnswerStyle, TutorPosition, TutorSnapshot } from "../api/types";

/** Polling stays under the server's 5 requests per second per address (API_SPECIFICATION.md). */
export const POLL_MS = 700;
const MAX_POLL_FAILURES = 5;

export interface UseTutor {
  /** null until the first load succeeds. Stays null when the server has no tutor (feature hidden). */
  tutor: TutorSnapshot | null;
  /** A request is in flight: buttons that start another one should be disabled. */
  busy: boolean;
  /** A message for the student, or null. */
  error: string | null;
  interrupt(place: TutorPosition): Promise<TutorSnapshot | null>;
  ask(question: string, style: AnswerStyle): Promise<TutorSnapshot | null>;
  /** Resolves with the server's reply; `resume_at` says where to continue. */
  resume(): Promise<TutorSnapshot | null>;
  finished(index: number): Promise<TutorSnapshot | null>;
  clearError(): void;
}

function messageFor(error: unknown): string {
  if (error instanceof ApiError) {
    if (error.status === 429) return "The tutor is busy right now. Please try again in a moment.";
    if (error.status === 409) return "That is not possible right now. The page has been refreshed.";
    if (error.status === 400) return "That could not be sent. Please check your question.";
    if (error.status === 0) return "Cannot reach the PodClass server.";
    return "Something went wrong. Please try again.";
  }
  return "Something went wrong. Please try again.";
}

/**
 * The tutor of one lesson: state from the server (one source of truth, so a refresh restores it),
 * the four moves, and polling while an answer is being made.
 * `enabled`: false until the lesson itself has loaded.
 */
export function useTutor(api: ApiClient, lessonId: string, enabled: boolean): UseTutor {
  const [tutor, setTutor] = useState<TutorSnapshot | null>(null);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const alive = useRef(true);
  useEffect(() => {
    alive.current = true;
    return () => {
      alive.current = false;
    };
  }, []);

  // Load once (and again if the lesson changes).
  useEffect(() => {
    if (!enabled) return;
    const controller = new AbortController();
    api
      .getTutor(lessonId, controller.signal)
      .then((snapshot) => setTutor(snapshot))
      .catch(() => {
        // No tutor available (old server, network): the lesson still works, the panel stays hidden.
      });
    return () => controller.abort();
  }, [api, lessonId, enabled]);

  // While an answer is being made, ask again every POLL_MS.
  const waiting = tutor !== null && tutor.active_answer !== null;
  useEffect(() => {
    if (!waiting) return;
    const controller = new AbortController();
    let timer: ReturnType<typeof setTimeout> | undefined;
    let failures = 0;
    const tick = () => {
      api
        .getTutor(lessonId, controller.signal)
        .then((snapshot) => {
          failures = 0;
          setTutor(snapshot);
          if (snapshot.active_answer !== null) timer = setTimeout(tick, POLL_MS);
        })
        .catch((cause: unknown) => {
          if (controller.signal.aborted) return;
          failures += 1;
          if (failures >= MAX_POLL_FAILURES) {
            setError(messageFor(cause));
            return;
          }
          timer = setTimeout(tick, POLL_MS * 2);
        });
    };
    timer = setTimeout(tick, POLL_MS);
    return () => {
      controller.abort();
      if (timer !== undefined) clearTimeout(timer);
    };
  }, [api, lessonId, waiting]);

  const run = useCallback(
    async (call: () => Promise<TutorSnapshot>): Promise<TutorSnapshot | null> => {
      setBusy(true);
      setError(null);
      try {
        const snapshot = await call();
        if (alive.current) setTutor(snapshot);
        return snapshot;
      } catch (cause) {
        if (!alive.current) return null;
        setError(messageFor(cause));
        if (cause instanceof ApiError && (cause.status === 409 || cause.status === 429)) {
          // The server is the truth: show what it says now.
          api.getTutor(lessonId).then((s) => alive.current && setTutor(s)).catch(() => undefined);
        }
        return null;
      } finally {
        if (alive.current) setBusy(false);
      }
    },
    [api, lessonId],
  );

  return {
    tutor,
    busy,
    error,
    interrupt: useCallback((place) => run(() => api.tutorInterrupt(lessonId, place)), [api, lessonId, run]),
    ask: useCallback((question, style) => run(() => api.tutorAsk(lessonId, question, style)), [api, lessonId, run]),
    resume: useCallback(() => run(() => api.tutorResume(lessonId)), [api, lessonId, run]),
    // Background bookkeeping: a failure here must not put a message in front of the student.
    finished: useCallback(
      async (index) => {
        try {
          const snapshot = await api.tutorFinished(lessonId, index);
          if (alive.current) setTutor(snapshot);
          return snapshot;
        } catch {
          return null;
        }
      },
      [api, lessonId],
    ),
    clearError: useCallback(() => setError(null), []),
  };
}
