/**
 * What the browser remembers (and nothing more):
 *   - a short list of lessons opened here: id, title, dates. NEVER the notes the user pasted,
 *     NEVER audio (the server keeps both),
 *   - where the listener stopped in each lesson: part number and second.
 * Everything is best-effort: storage can be missing, full or blocked (private windows), and the
 * app must then work exactly as before, just without "continue".
 */
export interface RememberedLesson {
  id: string;
  title: string;
  lastOpenedAt: number; // ms since epoch
}

export interface SavedPosition {
  lessonId: string;
  /** Segment index being played. */
  part: number;
  /** Seconds into that part. */
  seconds: number;
  updatedAt: number;
}

export interface LessonStore {
  /** Newest first. */
  listRecent(limit: number): Promise<Array<RememberedLesson & { position: SavedPosition | null }>>;
  /** Adds or updates a lesson; keeps the stored title when `title` is empty. */
  touchLesson(id: string, title: string): Promise<void>;
  removeLesson(id: string): Promise<void>;
  getPosition(lessonId: string): Promise<SavedPosition | null>;
  savePosition(lessonId: string, part: number, seconds: number): Promise<void>;
  clearPosition(lessonId: string): Promise<void>;
}

export const MAX_REMEMBERED = 50;

/** Positions this close to the end of a part are not worth resuming. */
export const sanePosition = (seconds: number): number => (Number.isFinite(seconds) && seconds > 0 ? Math.round(seconds * 10) / 10 : 0);
