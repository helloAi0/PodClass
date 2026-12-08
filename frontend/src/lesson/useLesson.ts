import { useEffect, useReducer } from "react";
import type { ApiClient } from "../api/client";
import { ApiError } from "../api/client";
import { TERMINAL_EVENTS } from "../api/types";
import { initialLessonState, lessonReducer, type LessonState } from "./lessonState";

/** The part of the browser's EventSource that we use (so tests can fake it). */
export interface EventSourceLike {
  readonly readyState: number;
  onopen: ((event: Event) => void) | null;
  onerror: ((event: Event) => void) | null;
  addEventListener(name: string, listener: (event: MessageEvent<string>) => void): void;
  close(): void;
}
export type EventSourceFactory = (url: string) => EventSourceLike;

const EVENT_NAMES = ["lesson.title", "segment.ready", ...TERMINAL_EVENTS] as const;
const CLOSED = 2;

const browserEventSource: EventSourceFactory = (url) => new EventSource(url);

function describe(error: unknown): string {
  if (error instanceof ApiError) {
    return error.status === 404 ? "This lesson does not exist." : error.message;
  }
  return "Could not load the lesson.";
}

/**
 * Loads a lesson (GET) and, while it is still generating, follows its live event stream.
 * A finished lesson is shown from the GET alone. The browser reconnects by itself and sends
 * Last-Event-ID; the reducer ignores events it already has, so replays are harmless.
 */
export function useLesson(
  api: ApiClient,
  lessonId: string | null,
  createEventSource: EventSourceFactory = browserEventSource,
): LessonState {
  const [state, dispatch] = useReducer(lessonReducer, initialLessonState);

  useEffect(() => {
    if (lessonId === null) return;
    const abort = new AbortController();
    let source: EventSourceLike | null = null;
    let disposed = false;

    const closeSource = () => {
      source?.close();
      source = null;
    };

    function follow(id: string) {
      dispatch({ type: "connection", connection: "connecting" });
      const es = createEventSource(api.eventsUrl(id));
      source = es;
      es.onopen = () => dispatch({ type: "connection", connection: "open" });
      es.onerror = () => {
        if (disposed) return;
        dispatch({ type: "connection", connection: es.readyState === CLOSED ? "closed" : "reconnecting" });
      };
      for (const name of EVENT_NAMES) {
        es.addEventListener(name, (event) => {
          if (disposed) return;
          let data: unknown = null;
          try {
            data = JSON.parse(event.data);
          } catch {
            return; // a malformed event is dropped, never thrown into React
          }
          dispatch({ type: "event", name, data });
          if ((TERMINAL_EVENTS as readonly string[]).includes(name)) {
            closeSource(); // otherwise EventSource would reconnect to a finished stream
            dispatch({ type: "connection", connection: "closed" });
          }
        });
      }
    }

    api
      .getLesson(lessonId, abort.signal)
      .then((lesson) => {
        if (disposed) return;
        dispatch({ type: "snapshot", lesson });
        if (lesson.status === "generating") follow(lessonId);
        else dispatch({ type: "connection", connection: "closed" });
      })
      .catch((error: unknown) => {
        if (disposed || (error instanceof DOMException && error.name === "AbortError")) return;
        dispatch({ type: "load-failed", message: describe(error), notFound: error instanceof ApiError && error.status === 404 });
      });

    return () => {
      disposed = true;
      abort.abort();
      closeSource();
    };
  }, [api, lessonId, createEventSource]);

  return lessonId === null ? initialLessonState : state;
}
