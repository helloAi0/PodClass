import { MAX_REMEMBERED, sanePosition, type LessonStore, type RememberedLesson, type SavedPosition } from "./store";

const DB_NAME = "podclass";
const DB_VERSION = 1;
const LESSONS = "lessons"; // keyPath: id
const POSITIONS = "positions"; // keyPath: lessonId

function request<T>(req: IDBRequest<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error ?? new Error("IndexedDB request failed"));
  });
}

function done(tx: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error ?? new Error("IndexedDB transaction failed"));
    tx.onabort = () => reject(tx.error ?? new Error("IndexedDB transaction aborted"));
  });
}

export function openDatabase(factory: IDBFactory): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const open = factory.open(DB_NAME, DB_VERSION);
    open.onupgradeneeded = () => {
      // Version 1. A later version adds `if (event.oldVersion < 2)` steps here.
      const db = open.result;
      db.createObjectStore(LESSONS, { keyPath: "id" });
      db.createObjectStore(POSITIONS, { keyPath: "lessonId" });
    };
    open.onsuccess = () => resolve(open.result);
    open.onerror = () => reject(open.error ?? new Error("cannot open IndexedDB"));
    open.onblocked = () => reject(new Error("IndexedDB is blocked by another tab"));
  });
}

export class IdbStore implements LessonStore {
  constructor(
    private readonly db: IDBDatabase,
    private readonly now: () => number = Date.now,
  ) {}

  async listRecent(limit: number) {
    const tx = this.db.transaction([LESSONS, POSITIONS], "readonly");
    const lessons = (await request(tx.objectStore(LESSONS).getAll())) as RememberedLesson[];
    const positions = (await request(tx.objectStore(POSITIONS).getAll())) as SavedPosition[];
    const byLesson = new Map(positions.map((p) => [p.lessonId, p]));
    return lessons
      .sort((a, b) => b.lastOpenedAt - a.lastOpenedAt)
      .slice(0, limit)
      .map((lesson) => ({ ...lesson, position: byLesson.get(lesson.id) ?? null }));
  }

  async touchLesson(id: string, title: string) {
    const tx = this.db.transaction([LESSONS, POSITIONS], "readwrite");
    const lessons = tx.objectStore(LESSONS);
    const old = (await request(lessons.get(id))) as RememberedLesson | undefined;
    lessons.put({ id, title: title !== "" ? title : (old?.title ?? ""), lastOpenedAt: this.now() } satisfies RememberedLesson);
    // Keep the list bounded: forget the oldest beyond MAX_REMEMBERED (and their positions).
    const all = ((await request(lessons.getAll())) as RememberedLesson[]).sort((a, b) => b.lastOpenedAt - a.lastOpenedAt);
    for (const old of all.slice(MAX_REMEMBERED)) {
      lessons.delete(old.id);
      tx.objectStore(POSITIONS).delete(old.id);
    }
    await done(tx);
  }

  async removeLesson(id: string) {
    const tx = this.db.transaction([LESSONS, POSITIONS], "readwrite");
    tx.objectStore(LESSONS).delete(id);
    tx.objectStore(POSITIONS).delete(id);
    await done(tx);
  }

  async getPosition(lessonId: string) {
    const tx = this.db.transaction(POSITIONS, "readonly");
    return ((await request(tx.objectStore(POSITIONS).get(lessonId))) as SavedPosition | undefined) ?? null;
  }

  async savePosition(lessonId: string, part: number, seconds: number) {
    const tx = this.db.transaction(POSITIONS, "readwrite");
    tx.objectStore(POSITIONS).put({ lessonId, part, seconds: sanePosition(seconds), updatedAt: this.now() } satisfies SavedPosition);
    await done(tx);
  }

  async clearPosition(lessonId: string) {
    const tx = this.db.transaction(POSITIONS, "readwrite");
    tx.objectStore(POSITIONS).delete(lessonId);
    await done(tx);
  }
}
