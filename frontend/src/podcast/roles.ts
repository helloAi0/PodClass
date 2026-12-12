import type { HostRole, Podcast, PodcastTurn } from "../api/types";
import { PODCAST_PAUSE_MS } from "../api/types";

export const ROLE_LABEL: Record<HostRole, string> = {
  presenter: "Presenter",
  expert: "Expert",
  student: "Curious student",
};

export function rolesOf(hosts: 2 | 3): HostRole[] {
  return hosts === 3 ? ["presenter", "expert", "student"] : ["presenter", "expert"];
}

/** Start time (seconds) of every turn in the finished episode: the turns' lengths plus a pause before each turn but the first. */
export function turnStarts(turns: readonly PodcastTurn[]): number[] {
  const starts: number[] = [];
  let atMs = 0; // whole milliseconds, so the sums stay exact
  for (const turn of turns) {
    starts.push(atMs / 1000);
    atMs += (turn.duration_ms ?? 0) + PODCAST_PAUSE_MS;
  }
  return starts;
}

/** Which turn is speaking at `seconds` into the episode (a pause belongs to the turn before it). -1 if unknown. */
export function turnAt(podcast: Podcast, seconds: number): number {
  if (podcast.turns.length === 0 || podcast.turns.some((t) => t.duration_ms === null)) return -1;
  const starts = turnStarts(podcast.turns);
  let current = 0;
  starts.forEach((start, i) => {
    if (seconds >= start) current = i;
  });
  return current;
}

/** How many turns have been voiced so far. */
export const voicedCount = (podcast: Podcast): number => podcast.turns.filter((t) => t.audio_url !== null).length;
