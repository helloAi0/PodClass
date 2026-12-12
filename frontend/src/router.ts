import { useEffect, useState } from "react";

export type Route =
  | { page: "new" }
  | { page: "lesson"; id: string }
  | { page: "podcasts" }
  | { page: "podcast"; id: string };

const LESSON_ID = /^lsn_[0-9a-f]{16}$/;
const PODCAST_ID = /^pod_[0-9a-f]{16}$/;

/** "#/lesson/lsn_…" → lesson page; anything else (including a malformed id) → the input page. */
export function parseHash(hash: string): Route {
  if (hash === "#/podcast" || hash === "#/podcast/") return { page: "podcasts" };
  const podcast = /^#\/podcast\/([^/?#]+)$/.exec(hash)?.[1];
  if (podcast !== undefined) return PODCAST_ID.test(podcast) ? { page: "podcast", id: podcast } : { page: "new" };
  const match = /^#\/lesson\/([^/?#]+)$/.exec(hash);
  const id = match?.[1];
  return id !== undefined && LESSON_ID.test(id) ? { page: "lesson", id } : { page: "new" };
}

export const podcastHash = (id: string): string => `#/podcast/${id}`;
export const studioHash = "#/podcast";

export const lessonHash = (id: string): string => `#/lesson/${id}`;

/** The route follows the URL hash, so refresh and the back button just work. */
export function useRoute(): Route {
  const [hash, setHash] = useState(() => window.location.hash);
  useEffect(() => {
    const onChange = () => setHash(window.location.hash);
    window.addEventListener("hashchange", onChange);
    return () => window.removeEventListener("hashchange", onChange);
  }, []);
  return parseHash(hash);
}
