import { act, fireEvent, render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { StrictMode } from "react";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { MemoryStore } from "../storage/memoryStore";
import { FakeAudio } from "../test/FakeAudio";
import { FakeEventSource, jsonResponse, lesson, segment } from "../test/fakes";
import { LessonPage } from "./LessonPage";

const ID = "lsn_0123456789abcdef";
const factory = (url: string) => new FakeEventSource(url);

let audio: FakeAudio;
let store: MemoryStore;
const audioFactory = () => audio;

function setup(responses: Record<string, () => Response>) {
  const fetchImpl = vi.fn((input: RequestInfo | URL, init?: RequestInit) => {
    const key = `${init?.method ?? "GET"} ${String(input)}`;
    const handler = responses[key];
    return Promise.resolve(handler ? handler() : jsonResponse(404, { error: { code: "not_found", message: "no" } }));
  });
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const onNew = vi.fn();
  const view = render(<LessonPage api={api} lessonId={ID} onNew={onNew} createEventSource={factory} createAudio={audioFactory} store={store} />);
  return { fetchImpl, onNew, unmount: view.unmount };
}

beforeEach(() => {
  FakeEventSource.instances = [];
  audio = new FakeAudio();
  store = new MemoryStore();
});

describe("LessonPage", () => {
  it("shows parts as they arrive, with equations rendered, and the narration on request", async () => {
    setup({ [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson()) });
    expect(screen.getByText("Loading…")).toBeInTheDocument();
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    const es = FakeEventSource.instances[0]!;
    expect(screen.getByRole("status", { name: "Lesson status" })).toHaveTextContent("Preparing your lesson… (0 parts so far)");

    act(() => es.emit("lesson.title", { title: "Ohm's law" }));
    act(() =>
      es.emit(
        "segment.ready",
        segment(0, { kind: "equation_walkthrough", display_text: "$$V = I R$$", spoken_text: "Voltage equals current times resistance." }),
      ),
    );
    expect(screen.getByRole("heading", { level: 1 })).toHaveTextContent("Ohm's law");
    expect(screen.getByRole("status", { name: "Lesson status" })).toHaveTextContent("(1 part so far)");
    const card = screen.getByRole("article", { name: /Part 1: Equation/ });
    expect(card.querySelector(".katex")).not.toBeNull();
    expect(card).toHaveTextContent("Voltage equals current times resistance.");
    expect(card.textContent).not.toContain("$$");

    act(() => es.emit("lesson.completed", { status: "completed" }));
    expect(screen.getByRole("status", { name: "Lesson status" })).toHaveTextContent("Lesson ready");
    expect(screen.getByText("Part 1 of 1")).toBeInTheDocument();
    expect(screen.queryByRole("button", { name: "Stop" })).toBeNull();
  });

  it("shows a finished lesson at once (after a refresh) without opening a stream", async () => {
    setup({
      [`GET /api/v1/lessons/${ID}`]: () =>
        jsonResponse(200, lesson({ status: "completed", title: "Done", segments: [segment(0), segment(1)] })),
    });
    expect(await screen.findByText("Lesson ready")).toBeInTheDocument();
    expect(screen.getAllByRole("article")).toHaveLength(2);
    expect(FakeEventSource.instances).toHaveLength(0);
  });

  it("says when a part has no audio", async () => {
    setup({
      [`GET /api/v1/lessons/${ID}`]: () =>
        jsonResponse(200, lesson({ status: "completed", segments: [segment(0, { audio_url: null })] })),
    });
    expect(await screen.findByText(/No audio for this part/)).toBeInTheDocument();
  });

  it("stops a running lesson", async () => {
    const { fetchImpl } = setup({
      [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson()),
      [`POST /api/v1/lessons/${ID}/cancel`]: () => jsonResponse(202, { id: ID, status: "cancelling" }),
    });
    await userEvent.click(await screen.findByRole("button", { name: "Stop" }));
    await waitFor(() => expect(fetchImpl.mock.calls.some((c) => String(c[0]).endsWith("/cancel"))).toBe(true));
    expect(screen.getByRole("button", { name: "Stopping…" })).toBeDisabled();
    act(() => FakeEventSource.instances[0]!.emit("lesson.cancelled", { status: "cancelled" }));
    expect(screen.getByRole("status", { name: "Lesson status" })).toHaveTextContent("Stopped");
  });

  it("shows the reason when a lesson fails", async () => {
    setup({
      [`GET /api/v1/lessons/${ID}`]: () =>
        jsonResponse(200, lesson({ status: "failed", error: { code: "provider_unavailable", message: "The AI service is unavailable" } })),
    });
    expect(await screen.findByRole("alert")).toHaveTextContent("The AI service is unavailable");
  });

  it("says so when the lesson does not exist and offers a way back", async () => {
    const { onNew } = setup({});
    expect(await screen.findByRole("alert")).toHaveTextContent("This lesson does not exist.");
    await userEvent.click(screen.getByRole("button", { name: "Make a new lesson" }));
    expect(onNew).toHaveBeenCalled();
  });

  it("tells the user when the live connection drops", async () => {
    setup({ [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson()) });
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    act(() => FakeEventSource.instances[0]!.fail(false));
    expect(screen.getByText("Connection lost. Reconnecting…")).toBeInTheDocument();
  });

  describe("audio player", () => {
    const completed = (segments: ReturnType<typeof segment>[]) =>
      ({ [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson({ status: "completed", title: "T", segments })) });
    const url = (n: number) => `/api/v1/audio/${String(n).repeat(64)}.wav`;
    const seg = (i: number) => segment(i, { audio_url: url(i + 1) });

    it("plays nothing by itself; the Listen click starts part 1 and highlights it", async () => {
      setup(completed([seg(0), seg(1)]));
      const listen = await screen.findByRole("button", { name: "Listen to the lesson" });
      expect(audio.plays).toEqual([]);
      await userEvent.click(listen);
      expect(audio.plays).toEqual([url(1)]);
      act(() => audio.startPlaying(8));
      const cards = screen.getAllByRole("article");
      expect(cards[0]).toHaveAttribute("aria-current", "true");
      expect(cards[1]).not.toHaveAttribute("aria-current");
      expect(screen.getByRole("status", { name: "Player status" })).toHaveTextContent("Part 1 of 2");
      expect(screen.getByRole("button", { name: "Pause" })).toBeInTheDocument();
    });

    it("moves on to the next part and moves the highlight with it", async () => {
      setup(completed([seg(0), seg(1)]));
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(8));
      act(() => audio.finish());
      expect(audio.src).toBe(url(2));
      expect(screen.getAllByRole("article")[1]).toHaveAttribute("aria-current", "true");
    });

    it("plays from a chosen card", async () => {
      setup(completed([seg(0), seg(1), seg(2)]));
      const buttons = await screen.findAllByRole("button", { name: "Play from here" });
      await userEvent.click(buttons[2]!);
      expect(audio.plays).toEqual([url(3)]);
    });

    it("pauses, changes speed and seeks from the controls", async () => {
      setup(completed([seg(0)]));
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(20));
      await userEvent.selectOptions(screen.getByLabelText("Playback speed"), "1.5");
      expect(audio.playbackRate).toBe(1.5);
      fireEvent.change(screen.getByLabelText("Position in this part"), { target: { value: "55" } });
      expect(audio.currentTime).toBe(5.5);
      await userEvent.click(screen.getByRole("button", { name: "Pause" }));
      expect(audio.paused).toBe(true);
      expect(screen.getByRole("button", { name: "Play" })).toBeInTheDocument();
    });

    it("keeps playing while later parts are still being made, then waits and continues", async () => {
      setup({ [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson({ segments: [seg(0)] })) });
      await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(5));
      act(() => audio.finish());
      expect(screen.getByRole("status", { name: "Player status" })).toHaveTextContent("Waiting for the next part");
      act(() => FakeEventSource.instances[0]!.emit("segment.ready", seg(1)));
      expect(audio.src).toBe(url(2));
    });

    it("still works under React StrictMode (effects run, clean up and run again)", async () => {
      const fetchImpl = vi.fn(() => Promise.resolve(jsonResponse(200, lesson({ status: "completed", segments: [seg(0)] }))));
      const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
      render(
        <StrictMode>
          <LessonPage api={api} lessonId={ID} onNew={vi.fn()} createEventSource={factory} createAudio={audioFactory} store={store} />
        </StrictMode>,
      );
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      expect(audio.plays).toEqual([url(1)]);
      act(() => audio.startPlaying(5));
      act(() => audio.finish());
      expect(screen.getByRole("status", { name: "Player status" })).toHaveTextContent("Finished");
    });

    it("shows no player for a text-only lesson", async () => {
      setup(completed([segment(0, { audio_url: null }), segment(1, { audio_url: null })]));
      await screen.findByText("Lesson ready");
      expect(screen.queryByRole("region", { name: "Audio player" })).toBeNull();
    });

    it("never plays a URL that is not one of ours", async () => {
      setup(completed([segment(0, { audio_url: "https://evil.example/x.wav" })]));
      await screen.findByText("Lesson ready");
      expect(screen.queryByRole("region", { name: "Audio player" })).toBeNull();
      expect(audio.plays).toEqual([]);
    });

    it("stops the sound when the page is left", async () => {
      const { unmount } = setup(completed([seg(0)]));
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(5));
      unmount();
      expect(audio.paused).toBe(true);
      expect(audio.src).toBe("");
    });
  });

  describe("remembering", () => {
    const url = (n: number) => `/api/v1/audio/${String(n).repeat(64)}.wav`;
    const seg = (i: number) => segment(i, { audio_url: url(i + 1) });
    const done = (title = "Ohm's law") => ({
      [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson({ status: "completed", title, segments: [seg(0), seg(1), seg(2)] })),
    });

    it("adds an opened lesson to the recent list with its title", async () => {
      setup(done());
      await screen.findByText("Lesson ready");
      await waitFor(async () => expect((await store.listRecent(5))[0]).toMatchObject({ id: ID, title: "Ohm's law" }));
    });

    it("does not remember a lesson that does not exist, and forgets one that vanished", async () => {
      await store.touchLesson(ID, "Old");
      setup({});
      await screen.findByText("This lesson does not exist.");
      await waitFor(async () => expect(await store.listRecent(5)).toEqual([]));
    });

    it("keeps a lesson in the list when the server is merely unreachable", async () => {
      await store.touchLesson(ID, "Old");
      const api = createApiClient({ fetchImpl: (() => Promise.reject(new TypeError("down"))) as typeof fetch });
      render(<LessonPage api={api} lessonId={ID} onNew={vi.fn()} createEventSource={factory} createAudio={audioFactory} store={store} />);
      await screen.findByRole("alert");
      expect(await store.listRecent(5)).toHaveLength(1);
    });

    it("offers Continue at the saved spot and starts exactly there", async () => {
      await store.savePosition(ID, 1, 41);
      setup(done());
      const button = await screen.findByRole("button", { name: "Continue from part 2 (0:41)" });
      expect(audio.plays).toEqual([]); // offering is not playing
      await userEvent.click(button);
      expect(audio.plays).toEqual([url(2)]);
      act(() => audio.startPlaying(60));
      expect(audio.currentTime).toBe(41);
      expect(screen.queryByRole("button", { name: /Continue from/ })).toBeNull();
    });

    it("does not offer Continue for the very beginning, or for a part that no longer exists", async () => {
      await store.savePosition(ID, 0, 1.2);
      const first = setup(done());
      await screen.findByText("Lesson ready");
      expect(screen.queryByRole("button", { name: /Continue from/ })).toBeNull();
      first.unmount();
      await store.savePosition(ID, 7, 30);
      setup(done());
      await screen.findByText("Lesson ready");
      expect(screen.queryByRole("button", { name: /Continue from/ })).toBeNull();
    });

    it("saves the position while listening, on pause, and clears it when the lesson has been heard", async () => {
      setup(done());
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(30));
      act(() => {
        audio.currentTime = 12;
        audio.fire("timeupdate");
      });
      await userEvent.click(screen.getByRole("button", { name: "Pause" }));
      await waitFor(async () => expect(await store.getPosition(ID)).toMatchObject({ part: 0, seconds: 12 }));
      await userEvent.click(screen.getByRole("button", { name: "Play" }));
      for (let i = 0; i < 3; i++) {
        act(() => audio.startPlaying(5));
        act(() => audio.finish());
      }
      await waitFor(async () => expect(await store.getPosition(ID)).toBeNull());
    });

    it("does not overwrite the saved spot with 0:00 while the part is still loading", async () => {
      await store.savePosition(ID, 1, 41);
      setup(done());
      await userEvent.click(await screen.findByRole("button", { name: /Continue from part 2/ }));
      await new Promise((r) => setTimeout(r, 20)); // loading: duration unknown
      expect(await store.getPosition(ID)).toMatchObject({ part: 1, seconds: 41 });
    });

    it("saves when the tab is hidden", async () => {
      setup(done());
      await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
      act(() => audio.startPlaying(30));
      act(() => {
        audio.currentTime = 7.3;
        audio.fire("timeupdate");
      });
      act(() => {
        Object.defineProperty(document, "visibilityState", { value: "hidden", configurable: true });
        document.dispatchEvent(new Event("visibilitychange"));
      });
      await waitFor(async () => expect((await store.getPosition(ID))?.seconds).toBe(7.3));
      Object.defineProperty(document, "visibilityState", { value: "visible", configurable: true });
    });
  });
});
