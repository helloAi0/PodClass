import { IDBDatabase, IDBFactory } from "fake-indexeddb";
import { beforeEach, describe, expect, it } from "vitest";
import { createStore } from "./createStore";
import { IdbStore, openDatabase } from "./idbStore";
import { MemoryStore } from "./memoryStore";
import { MAX_REMEMBERED, type LessonStore } from "./store";

let clock = 1000;
const now = () => ++clock;

const makers: Array<[string, () => Promise<LessonStore>]> = [
  ["MemoryStore", () => Promise.resolve(new MemoryStore(now))],
  ["IdbStore (fake-indexeddb)", async () => new IdbStore(await openDatabase(new IDBFactory()), now)],
];

describe.each(makers)("%s", (_name, make) => {
  let store: LessonStore;
  beforeEach(async () => {
    clock = 1000;
    store = await make();
  });

  it("lists lessons newest first with their saved position", async () => {
    await store.touchLesson("a", "First");
    await store.touchLesson("b", "Second");
    await store.savePosition("a", 2, 41.26);
    const list = await store.listRecent(10);
    expect(list.map((l) => l.id)).toEqual(["b", "a"]);
    expect(list[1]).toMatchObject({ title: "First", position: { part: 2, seconds: 41.3 } });
    expect(list[0]?.position).toBeNull();
  });

  it("opening a lesson again moves it to the top and keeps its title when the new one is empty", async () => {
    await store.touchLesson("a", "Ohm's law");
    await store.touchLesson("b", "Other");
    await store.touchLesson("a", "");
    const list = await store.listRecent(10);
    expect(list.map((l) => l.id)).toEqual(["a", "b"]);
    expect(list[0]?.title).toBe("Ohm's law");
  });

  it("respects the limit", async () => {
    for (const id of ["a", "b", "c"]) await store.touchLesson(id, id);
    expect(await store.listRecent(2)).toHaveLength(2);
  });

  it("overwrites and clears a position", async () => {
    await store.touchLesson("a", "A");
    await store.savePosition("a", 0, 5);
    await store.savePosition("a", 1, 9);
    expect(await store.getPosition("a")).toMatchObject({ part: 1, seconds: 9 });
    await store.clearPosition("a");
    expect(await store.getPosition("a")).toBeNull();
    expect(await store.getPosition("never")).toBeNull();
  });

  it("removing a lesson also removes its position", async () => {
    await store.touchLesson("a", "A");
    await store.savePosition("a", 1, 3);
    await store.removeLesson("a");
    expect(await store.listRecent(10)).toEqual([]);
    expect(await store.getPosition("a")).toBeNull();
  });

  it("rejects nonsense seconds by storing 0", async () => {
    await store.savePosition("a", 0, Number.NaN);
    expect((await store.getPosition("a"))?.seconds).toBe(0);
    await store.savePosition("a", 0, -4);
    expect((await store.getPosition("a"))?.seconds).toBe(0);
  });

  it(`remembers at most ${MAX_REMEMBERED} lessons and drops the oldest with their positions`, async () => {
    for (let i = 0; i < MAX_REMEMBERED + 3; i++) {
      await store.touchLesson(`l${i}`, `T${i}`);
      await store.savePosition(`l${i}`, 0, 1);
    }
    const list = await store.listRecent(1000);
    expect(list).toHaveLength(MAX_REMEMBERED);
    expect(list.some((l) => l.id === "l0")).toBe(false);
    expect(await store.getPosition("l0")).toBeNull();
    expect(list[0]?.id).toBe(`l${MAX_REMEMBERED + 2}`);
  });
});

describe("IdbStore persistence", () => {
  it("survives closing and reopening the database (a page reload)", async () => {
    const factory = new IDBFactory();
    const first = await openDatabase(factory);
    const a = new IdbStore(first, now);
    await a.touchLesson("a", "Kept");
    await a.savePosition("a", 2, 12);
    first.close();
    const b = new IdbStore(await openDatabase(factory), now);
    expect((await b.listRecent(5))[0]).toMatchObject({ id: "a", title: "Kept", position: { part: 2, seconds: 12 } });
  });
});

describe("createStore (never throws)", () => {
  it("works on a real (fake) IndexedDB", async () => {
    const store = createStore(new IDBFactory());
    await store.touchLesson("a", "T");
    expect(await store.listRecent(5)).toHaveLength(1);
  });

  it("falls back to memory when IndexedDB is missing", async () => {
    const store = createStore(undefined);
    await store.touchLesson("a", "T");
    expect(await store.listRecent(5)).toHaveLength(1);
  });

  it("falls back to memory when opening IndexedDB fails", async () => {
    const broken = { open: () => { throw new Error("SecurityError"); } } as unknown as IDBFactory;
    const store = createStore(broken);
    await store.savePosition("a", 1, 2);
    expect(await store.getPosition("a")).toMatchObject({ part: 1 });
  });

  it("returns empty results instead of throwing when the backend fails mid-way", async () => {
    const factory = new IDBFactory();
    const store = createStore(factory);
    await store.touchLesson("a", "T");
    // Break the database underneath: every later transaction throws.
    const original = IDBDatabase.prototype.transaction;
    IDBDatabase.prototype.transaction = () => { throw new DOMException("full", "QuotaExceededError"); };
    try {
      expect(await store.listRecent(5)).toEqual([]);
      await expect(store.savePosition("a", 1, 1)).resolves.toBeUndefined();
      expect(await store.getPosition("a")).toBeNull();
    } finally {
      IDBDatabase.prototype.transaction = original;
    }
  });
});
