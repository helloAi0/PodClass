import { useEffect, useRef, useState } from "react";
import type { LessonStore, SavedPosition } from "../storage/store";
import type { PlayerState } from "./PlayerController";

const SAVE_EVERY_SECONDS = 5;
/** A saved spot is only worth offering if it is somewhere past the very start. */
const worthOffering = (p: SavedPosition): boolean => p.part > 0 || p.seconds >= 3;

/**
 * Remembers the lesson (for the "recent" list) and where the listener is, and offers "Continue".
 * Writes happen at most every few seconds, on pause, and when the tab is hidden or closed.
 */
export function usePlaybackMemory(
  store: LessonStore,
  lessonId: string,
  /** null until the lesson has loaded: a lesson that does not exist must not be remembered. */
  title: string | null,
  state: PlayerState,
): { saved: SavedPosition | null } {
  const [saved, setSaved] = useState<SavedPosition | null>(null);
  const latest = useRef(state);
  latest.current = state;

  // Remember that this lesson was opened (and its title once known).
  useEffect(() => {
    if (title !== null) void store.touchLesson(lessonId, title);
  }, [store, lessonId, title]);

  // Load the saved spot once per lesson.
  useEffect(() => {
    let cancelled = false;
    void store.getPosition(lessonId).then((position) => {
      if (!cancelled) setSaved(position !== null && worthOffering(position) ? position : null);
    });
    return () => {
      cancelled = true;
    };
  }, [store, lessonId]);

  const started = state.currentIndex !== null;
  const bucket = Math.floor(state.position / SAVE_EVERY_SECONDS);
  useEffect(() => {
    // `duration === 0`: the part is still loading; position 0 would overwrite a good saved spot.
    if (state.status === "finished") {
      void store.clearPosition(lessonId);
    } else if (state.currentIndex !== null && state.duration > 0 && state.status !== "error") {
      void store.savePosition(lessonId, state.currentIndex, state.position);
    }
    // bucket: while playing, save only when the position crosses a 5-second boundary.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [store, lessonId, state.status, state.currentIndex, bucket]);

  useEffect(() => {
    const flush = () => {
      const s = latest.current;
      if (s.currentIndex !== null && s.duration > 0 && s.status !== "finished") {
        void store.savePosition(lessonId, s.currentIndex, s.position);
      }
    };
    const onVisibility = () => {
      if (document.visibilityState === "hidden") flush();
    };
    document.addEventListener("visibilitychange", onVisibility);
    window.addEventListener("pagehide", flush);
    return () => {
      document.removeEventListener("visibilitychange", onVisibility);
      window.removeEventListener("pagehide", flush);
    };
  }, [store, lessonId]);

  return { saved: started ? null : saved };
}
