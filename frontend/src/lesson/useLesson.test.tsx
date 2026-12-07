import { act, renderHook, waitFor } from "@testing-library/react";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { FakeEventSource, jsonResponse, lesson, segment } from "../test/fakes";
import { useLesson } from "./useLesson";

const ID = "lsn_0123456789abcdef";
const factory = (url: string) => new FakeEventSource(url);

function setup(initial: ReturnType<typeof lesson>) {
  const fetchImpl = vi.fn(() => Promise.resolve(jsonResponse(200, initial)));
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  return { api, fetchImpl };
}

beforeEach(() => {
  FakeEventSource.instances = [];
});

describe("useLesson", () => {
  it("does nothing without an id", () => {
    const { api, fetchImpl } = setup(lesson());
    const { result } = renderHook(() => useLesson(api, null, factory));
    expect(result.current.lesson).toBeNull();
    expect(fetchImpl).not.toHaveBeenCalled();
  });

  it("shows a finished lesson from the GET alone and opens no stream", async () => {
    const { api } = setup(lesson({ status: "completed", title: "T", segments: [segment(0)] }));
    const { result } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(result.current.lesson?.status).toBe("completed"));
    expect(FakeEventSource.instances).toHaveLength(0);
    expect(result.current.connection).toBe("closed");
  });

  it("follows a generating lesson live and closes the stream at the end", async () => {
    const { api } = setup(lesson());
    const { result } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    const es = FakeEventSource.instances[0]!;
    expect(es.url).toBe(`/api/v1/lessons/${ID}/events`);

    act(() => es.open());
    expect(result.current.connection).toBe("open");

    act(() => es.emit("lesson.title", { title: "Ohm" }));
    act(() => es.emit("segment.ready", segment(0)));
    expect(result.current.lesson?.title).toBe("Ohm");
    expect(result.current.lesson?.segments).toHaveLength(1);

    act(() => es.emit("segment.ready", segment(1)));
    act(() => es.emit("lesson.completed", { status: "completed" }));
    expect(result.current.lesson?.segments).toHaveLength(2);
    expect(result.current.lesson?.status).toBe("completed");
    expect(es.closed).toBe(true);
    expect(result.current.connection).toBe("closed");
  });

  it("shows 'reconnecting' on a transient error and 'closed' on a permanent one", async () => {
    const { api } = setup(lesson());
    const { result } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    const es = FakeEventSource.instances[0]!;
    act(() => es.fail(false));
    expect(result.current.connection).toBe("reconnecting");
    act(() => es.open());
    expect(result.current.connection).toBe("open");
    act(() => es.fail(true));
    expect(result.current.connection).toBe("closed");
  });

  it("drops a malformed event without crashing", async () => {
    const { api } = setup(lesson());
    const { result } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    const es = FakeEventSource.instances[0]!;
    act(() => es.emit("segment.ready", null, "{not json"));
    act(() => es.emit("segment.ready", segment(0)));
    expect(result.current.lesson?.segments).toHaveLength(1);
  });

  it("reports a missing lesson", async () => {
    const fetchImpl = vi.fn(() =>
      Promise.resolve(jsonResponse(404, { error: { code: "not_found", message: "no such lesson" } })),
    );
    const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
    const { result } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(result.current.loadError).toBe("This lesson does not exist."));
    expect(FakeEventSource.instances).toHaveLength(0);
  });

  it("closes the stream when the component goes away", async () => {
    const { api } = setup(lesson());
    const { unmount } = renderHook(() => useLesson(api, ID, factory));
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    unmount();
    expect(FakeEventSource.instances[0]!.closed).toBe(true);
  });

  it("ignores a late answer after the id changed (no state from the old lesson)", async () => {
    let release: (r: Response) => void = () => undefined;
    const fetchImpl = vi.fn(() => new Promise<Response>((resolve) => (release = resolve)));
    const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
    const { result, unmount } = renderHook(() => useLesson(api, ID, factory));
    unmount();
    await act(async () => release(jsonResponse(200, lesson())));
    expect(result.current.lesson).toBeNull();
    expect(FakeEventSource.instances).toHaveLength(0);
  });
});
