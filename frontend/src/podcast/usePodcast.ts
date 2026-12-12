import { useCallback, useEffect, useRef, useState } from "react";
import { ApiError, type ApiClient } from "../api/client";
import type { Podcast } from "../api/types";

export interface PodcastState {
  podcast: Podcast | null;
  /** A plain-language problem with loading (not with an action the person took). */
  loadError: string | null;
  notFound: boolean;
  /** Replace the stored copy right away (after an action whose reply carries the new podcast). */
  accept(podcast: Podcast): void;
  /** Ask the server again now. */
  refresh(): void;
}

/** True while the server is still working on this podcast (writing the script or voicing it). */
export function isBusy(podcast: Podcast | null): boolean {
  return podcast !== null && (podcast.status === "generating" || podcast.audio.status === "rendering");
}

/**
 * Loads a podcast and keeps it fresh while the server is working on it. Polling (once a second) is
 * used instead of the event stream on purpose: the page needs the whole podcast, and one request
 * every second is cheap, works through any proxy, and has no reconnect states to get wrong.
 */
export function usePodcast(api: ApiClient, id: string, pollMs = 1000): PodcastState {
  const [podcast, setPodcast] = useState<Podcast | null>(null);
  const [loadError, setLoadError] = useState<string | null>(null);
  const [notFound, setNotFound] = useState(false);
  const [tick, setTick] = useState(0);
  const latest = useRef<Podcast | null>(null);

  const accept = useCallback((next: Podcast) => {
    latest.current = next;
    setPodcast(next);
    setLoadError(null);
  }, []);
  const refresh = useCallback(() => setTick((t) => t + 1), []);

  useEffect(() => {
    const abort = new AbortController();
    let timer: ReturnType<typeof setTimeout> | null = null;
    let stopped = false;

    const load = () => {
      api
        .getPodcast(id, abort.signal)
        .then((next) => {
          if (stopped) return;
          accept(next);
          if (isBusy(next)) timer = setTimeout(load, pollMs);
        })
        .catch((error: unknown) => {
          if (stopped || (error instanceof DOMException && error.name === "AbortError")) return;
          if (error instanceof ApiError && error.status === 404) {
            setNotFound(true);
            return;
          }
          setLoadError(error instanceof ApiError ? error.message : "Could not load the podcast.");
          // a hiccup while the server is busy should not freeze the page: try again
          if (isBusy(latest.current) || latest.current === null) timer = setTimeout(load, Math.max(pollMs, 2000));
        });
    };
    load();
    return () => {
      stopped = true;
      abort.abort();
      if (timer !== null) clearTimeout(timer);
    };
  }, [api, id, pollMs, accept, tick]);

  return { podcast, loadError, notFound, accept, refresh };
}
