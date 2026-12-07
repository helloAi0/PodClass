import { act, render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { FakeEventSource, jsonResponse, lesson, segment } from "../test/fakes";
import { LessonPage } from "./LessonPage";

const ID = "lsn_0123456789abcdef";
const factory = (url: string) => new FakeEventSource(url);

function setup(responses: Record<string, () => Response>) {
  const fetchImpl = vi.fn((input: RequestInfo | URL, init?: RequestInit) => {
    const key = `${init?.method ?? "GET"} ${String(input)}`;
    const handler = responses[key];
    return Promise.resolve(handler ? handler() : jsonResponse(404, { error: { code: "not_found", message: "no" } }));
  });
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const onNew = vi.fn();
  render(<LessonPage api={api} lessonId={ID} onNew={onNew} createEventSource={factory} />);
  return { fetchImpl, onNew };
}

beforeEach(() => {
  FakeEventSource.instances = [];
});

describe("LessonPage", () => {
  it("shows parts as they arrive, with equations rendered, and the narration on request", async () => {
    setup({ [`GET /api/v1/lessons/${ID}`]: () => jsonResponse(200, lesson()) });
    expect(screen.getByText("Loading…")).toBeInTheDocument();
    await waitFor(() => expect(FakeEventSource.instances).toHaveLength(1));
    const es = FakeEventSource.instances[0]!;
    expect(screen.getByRole("status")).toHaveTextContent("Preparing your lesson… (0 parts so far)");

    act(() => es.emit("lesson.title", { title: "Ohm's law" }));
    act(() =>
      es.emit(
        "segment.ready",
        segment(0, { kind: "equation_walkthrough", display_text: "$$V = I R$$", spoken_text: "Voltage equals current times resistance." }),
      ),
    );
    expect(screen.getByRole("heading", { level: 1 })).toHaveTextContent("Ohm's law");
    expect(screen.getByRole("status")).toHaveTextContent("(1 part so far)");
    const card = screen.getByRole("article", { name: /Part 1: Equation/ });
    expect(card.querySelector(".katex")).not.toBeNull();
    expect(card).toHaveTextContent("Voltage equals current times resistance.");
    expect(card.textContent).not.toContain("$$");

    act(() => es.emit("lesson.completed", { status: "completed" }));
    expect(screen.getByRole("status")).toHaveTextContent("Lesson ready");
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
    expect(screen.getByRole("status")).toHaveTextContent("Stopped");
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
});
