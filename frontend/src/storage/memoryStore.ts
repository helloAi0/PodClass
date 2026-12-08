import { MAX_REMEMBERED, sanePosition, type LessonStore, type RememberedLesson, type SavedPosition } from "./store";

/** Used in tests and whenever IndexedDB is unavailable. Lives until the page is closed. */
export class MemoryStore implements LessonStore {
  private lessons = new Map<string, RememberedLesson>();
  private positions = new Map<string, SavedPosition>();
  constructor(private readonly now: () => number = Date.now) {}

  listRecent(limit: number) {
    return Promise.resolve(
      [...this.lessons.values()]
        .sort((a, b) => b.lastOpenedAt - a.lastOpenedAt)
        .slice(0, limit)
        .map((lesson) => ({ ...lesson, position: this.positions.get(lesson.id) ?? null })),
    );
  }
  touchLesson(id: string, title: string) {
    const old = this.lessons.get(id);
    this.lessons.set(id, { id, title: title !== "" ? title : (old?.title ?? ""), lastOpenedAt: this.now() });
    const overflow = [...this.lessons.values()].sort((a, b) => b.lastOpenedAt - a.lastOpenedAt).slice(MAX_REMEMBERED);
    for (const lesson of overflow) {
      this.lessons.delete(lesson.id);
      this.positions.delete(lesson.id);
    }
    return Promise.resolve();
  }
  removeLesson(id: string) {
    this.lessons.delete(id);
    this.positions.delete(id);
    return Promise.resolve();
  }
  getPosition(lessonId: string) {
    return Promise.resolve(this.positions.get(lessonId) ?? null);
  }
  savePosition(lessonId: string, part: number, seconds: number) {
    this.positions.set(lessonId, { lessonId, part, seconds: sanePosition(seconds), updatedAt: this.now() });
    return Promise.resolve();
  }
  clearPosition(lessonId: string) {
    this.positions.delete(lessonId);
    return Promise.resolve();
  }
}
