import { useCallback, useEffect, useState } from "react";
import { formatTime } from "../player/PlayerBar";
import { lessonHash } from "../router";
import type { LessonStore, RememberedLesson, SavedPosition } from "../storage/store";

type Entry = RememberedLesson & { position: SavedPosition | null };

/** Lessons opened in this browser, newest first, with "continue" when a spot is saved. */
export function RecentLessons({ store }: { store: LessonStore }) {
  const [entries, setEntries] = useState<Entry[] | null>(null);

  const refresh = useCallback(() => {
    void store.listRecent(8).then(setEntries);
  }, [store]);
  useEffect(refresh, [refresh]);

  if (entries === null || entries.length === 0) return null;
  return (
    <section className="card" aria-labelledby="recent-heading">
      <h2 id="recent-heading">Your recent lessons</h2>
      <ul className="recent-list">
        {entries.map((entry) => (
          <li key={entry.id}>
            <a href={lessonHash(entry.id)}>{entry.title !== "" ? entry.title : "Untitled lesson"}</a>
            {entry.position !== null && (entry.position.part > 0 || entry.position.seconds >= 3) && (
              <span className="muted">
                {" "}
                · continue from part {entry.position.part + 1} ({formatTime(entry.position.seconds)})
              </span>
            )}
            <button
              className="link-button"
              onClick={() => void store.removeLesson(entry.id).then(refresh)}
              aria-label={`Remove ${entry.title !== "" ? entry.title : "this lesson"} from the list`}
            >
              Remove
            </button>
          </li>
        ))}
      </ul>
      <p className="muted">Only titles and where you stopped are kept in this browser, not your notes.</p>
    </section>
  );
}
