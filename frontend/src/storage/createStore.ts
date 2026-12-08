import { IdbStore, openDatabase } from "./idbStore";
import { MemoryStore } from "./memoryStore";
import type { LessonStore } from "./store";

/**
 * A store that NEVER throws: every call swallows storage errors (full disk, blocked, private
 * window) so a storage problem can never break listening. If IndexedDB cannot be opened at all,
 * the in-memory store takes over.
 */
export function createStore(factory: IDBFactory | undefined = globalThis.indexedDB): LessonStore {
  const fallback = new MemoryStore();
  let real: Promise<LessonStore> | null = null;

  const backend = (): Promise<LessonStore> => {
    real ??= (async (): Promise<LessonStore> => {
      if (factory === undefined) return fallback;
      try {
        return new IdbStore(await openDatabase(factory));
      } catch {
        return fallback;
      }
    })();
    return real;
  };

  async function safe<T>(action: (store: LessonStore) => Promise<T>, onError: T): Promise<T> {
    try {
      return await action(await backend());
    } catch {
      return onError;
    }
  }

  return {
    listRecent: (limit) => safe((s) => s.listRecent(limit), []),
    touchLesson: (id, title) => safe((s) => s.touchLesson(id, title), undefined),
    removeLesson: (id) => safe((s) => s.removeLesson(id), undefined),
    getPosition: (id) => safe((s) => s.getPosition(id), null),
    savePosition: (id, part, seconds) => safe((s) => s.savePosition(id, part, seconds), undefined),
    clearPosition: (id) => safe((s) => s.clearPosition(id), undefined),
  };
}
