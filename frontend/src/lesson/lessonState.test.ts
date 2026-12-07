import { describe, expect, it } from "vitest";
import { lesson, segment } from "../test/fakes";
import { initialLessonState, lessonReducer, type LessonAction, type LessonState } from "./lessonState";

const run = (actions: LessonAction[], from: LessonState = initialLessonState) =>
  actions.reduce(lessonReducer, from);

describe("lessonReducer", () => {
  it("builds a lesson from a snapshot and then events", () => {
    const state = run([
      { type: "snapshot", lesson: lesson() },
      { type: "event", name: "lesson.title", data: { title: "Ohm's law" } },
      { type: "event", name: "segment.ready", data: segment(0) },
      { type: "event", name: "segment.ready", data: segment(1) },
      { type: "event", name: "lesson.completed", data: { status: "completed" } },
    ]);
    expect(state.lesson?.title).toBe("Ohm's law");
    expect(state.lesson?.segments.map((s) => s.index)).toEqual([0, 1]);
    expect(state.lesson?.status).toBe("completed");
  });

  it("never duplicates a segment when the stream replays what the snapshot already had", () => {
    const state = run([
      { type: "snapshot", lesson: lesson({ segments: [segment(0), segment(1)] }) },
      { type: "event", name: "segment.ready", data: segment(0) },
      { type: "event", name: "segment.ready", data: segment(1) },
      { type: "event", name: "segment.ready", data: segment(2) },
    ]);
    expect(state.lesson?.segments.map((s) => s.index)).toEqual([0, 1, 2]);
  });

  it("keeps segments in index order even when events arrive out of order", () => {
    const state = run([
      { type: "snapshot", lesson: lesson() },
      { type: "event", name: "segment.ready", data: segment(2) },
      { type: "event", name: "segment.ready", data: segment(0) },
      { type: "event", name: "segment.ready", data: segment(1) },
    ]);
    expect(state.lesson?.segments.map((s) => s.index)).toEqual([0, 1, 2]);
  });

  it("a finished lesson cannot be changed by a late terminal event", () => {
    const done = run([{ type: "snapshot", lesson: lesson({ status: "completed" }) }]);
    const after = run(
      [
        { type: "event", name: "lesson.failed", data: { error: { code: "x", message: "y" } } },
        { type: "event", name: "lesson.cancelled", data: {} },
      ],
      done,
    );
    expect(after.lesson?.status).toBe("completed");
  });

  it("records a failure with its error", () => {
    const state = run([
      { type: "snapshot", lesson: lesson() },
      { type: "event", name: "lesson.failed", data: { error: { code: "provider_unavailable", message: "down" } } },
    ]);
    expect(state.lesson).toMatchObject({ status: "failed", error: { code: "provider_unavailable", message: "down" } });
  });

  it("ignores malformed and unknown events", () => {
    const base = run([{ type: "snapshot", lesson: lesson() }]);
    const state = run(
      [
        { type: "event", name: "segment.ready", data: { index: "zero" } },
        { type: "event", name: "lesson.title", data: { title: 5 } },
        { type: "event", name: "something.new", data: {} },
        { type: "event", name: "segment.ready", data: null },
      ],
      base,
    );
    expect(state).toEqual(base);
  });

  it("keeps events that arrived before the snapshot", () => {
    const early = run([
      { type: "snapshot", lesson: lesson() },
      { type: "event", name: "segment.ready", data: segment(3) },
    ]);
    const state = run([{ type: "snapshot", lesson: lesson({ segments: [segment(0)] }) }], early);
    expect(state.lesson?.segments.map((s) => s.index)).toEqual([0, 3]);
  });

  it("ignores events before any lesson is known", () => {
    expect(run([{ type: "event", name: "segment.ready", data: segment(0) }])).toEqual(initialLessonState);
  });
});
