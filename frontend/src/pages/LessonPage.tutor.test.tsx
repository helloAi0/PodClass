import { act, fireEvent, render, screen, waitFor, within } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import type { TutorSnapshot } from "../api/types";
import { MemoryStore } from "../storage/memoryStore";
import { FakeAudio } from "../test/FakeAudio";
import { FakeEventSource, jsonResponse, lesson, segment, tutorAnswer, tutorSnapshot } from "../test/fakes";
import { LessonPage } from "./LessonPage";

const ID = "lsn_0123456789abcdef";
const TUTOR = `/api/v1/lessons/${ID}/tutor`;
const SEG0 = `/api/v1/audio/${"a".repeat(64)}.wav`;
const SEG1 = `/api/v1/audio/${"c".repeat(64)}.wav`;
const ANSWER_AUDIO = `/api/v1/audio/${"b".repeat(64)}.wav`;

let main: FakeAudio;
let answerAudios: FakeAudio[];
let store: MemoryStore;
// First audio element = the lesson's player, every later one = an answer's.
const audioFactory = () => {
  if (main && !mainTaken) {
    mainTaken = true;
    return main;
  }
  const a = new FakeAudio();
  answerAudios.push(a);
  return a;
};
let mainTaken = false;

interface Call {
  method: string;
  path: string;
  body: unknown;
}

/** A tiny stand-in for the server: the tutor state lives here and changes on POSTs, like the real one. */
function server(initial: TutorSnapshot, options: { tutorMissing?: boolean } = {}) {
  let snap = initial;
  const calls: Call[] = [];
  let interruptGate: Promise<void> | null = null;
  const responders: Record<string, (body: any) => Response | Promise<Response>> = {};
  const fetchImpl = vi.fn(async (input: RequestInfo | URL, init?: RequestInit) => {
    const path = String(input);
    const method = init?.method ?? "GET";
    const body = init?.body ? JSON.parse(String(init.body)) : undefined;
    calls.push({ method, path, body });
    if (path === `/api/v1/lessons/${ID}`) {
      return jsonResponse(200, lesson({ status: "completed", title: "Ohm's law", segments: [segment(0, { audio_url: SEG0 }), segment(1, { audio_url: SEG1 })] }));
    }
    if (options.tutorMissing && path.startsWith(TUTOR)) return jsonResponse(404, { error: { code: "not_found", message: "no" } });
    if (path === TUTOR && method === "GET") return jsonResponse(200, snap);
    if (path === `${TUTOR}/interrupt` && interruptGate) await interruptGate;
    const responder = responders[`${method} ${path}`];
    if (responder) return responder(body);
    return jsonResponse(404, { error: { code: "not_found", message: "no" } });
  });
  return {
    fetchImpl,
    calls,
    set: (s: TutorSnapshot) => (snap = s),
    get: () => snap,
    on: (key: string, r: (body: any) => Response | Promise<Response>) => (responders[key] = r),
    holdInterrupt: () => {
      let release!: () => void;
      interruptGate = new Promise<void>((resolve) => (release = resolve));
      return release;
    },
    posts: (suffix: string) => calls.filter((c) => c.method === "POST" && c.path === `${TUTOR}${suffix}`),
  };
}

function mount(s: ReturnType<typeof server>) {
  const api = createApiClient({ fetchImpl: s.fetchImpl as unknown as typeof fetch });
  return render(
    <LessonPage api={api} lessonId={ID} onNew={() => undefined} createEventSource={(url) => new FakeEventSource(url)} createAudio={audioFactory} store={store} />,
  );
}

async function listenAndPlay(seconds = 4.5) {
  await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
  act(() => main.startPlaying(10));
  main.currentTime = seconds;
}

beforeEach(() => {
  main = new FakeAudio();
  mainTaken = false;
  answerAudios = [];
  store = new MemoryStore();
  FakeEventSource.instances = [];
});

describe("LessonPage with the tutor", () => {
  it("shows no tutor at all when the server has none (the lesson still works)", async () => {
    mount(server(tutorSnapshot(), { tutorMissing: true }));
    await screen.findByText("Lesson ready");
    expect(screen.queryByRole("region", { name: "Ask the tutor" })).toBeNull();
    expect(screen.queryByRole("button", { name: "Interrupt and ask a question" })).toBeNull();
    expect(screen.getByRole("button", { name: "Listen to the lesson" })).toBeInTheDocument();
  });

  it("interrupt, ask, hear the answer, resume at the exact second", async () => {
    const s = server(tutorSnapshot());
    s.on(`POST ${TUTOR}/interrupt`, (body) => {
      s.set(tutorSnapshot({ state: "interrupted", resume_point: body }));
      return jsonResponse(200, s.get());
    });
    s.on(`POST ${TUTOR}/questions`, (body) => {
      s.set(tutorSnapshot({ state: "answering", resume_point: { segment_index: 0, offset_ms: 4500 }, active_answer: 1, answers: [tutorAnswer({ status: "pending", question: body.question, display_text: "", spoken_text: "", audio_url: null })] }));
      return jsonResponse(202, s.get());
    });
    s.on(`POST ${TUTOR}/resume`, () => {
      s.set(tutorSnapshot({ state: "playing", answers: s.get().answers }));
      return jsonResponse(200, { ...s.get(), resume_at: { segment_index: 0, offset_ms: 4500 } });
    });
    mount(s);
    await listenAndPlay(4.5);
    const askButton = screen.getByRole("button", { name: "Interrupt and ask a question" });
    await waitFor(() => expect(askButton).toBeEnabled());

    // The sound stops BEFORE the server answers: hold the reply back and look.
    const release = s.holdInterrupt();
    await userEvent.click(askButton);
    expect(main.paused).toBe(true);
    await waitFor(() => expect(s.posts("/interrupt")).toHaveLength(1));
    expect(s.posts("/interrupt")[0]!.body).toEqual({ segment_index: 0, offset_ms: 4500 });
    release();

    const panel = await screen.findByRole("region", { name: "Ask the tutor" });
    expect(panel).toHaveTextContent("The lesson is paused at part 1, 0:04");
    const box = within(panel).getByLabelText("Your question");
    await waitFor(() => expect(box).toHaveFocus());
    expect(within(panel).getByRole("button", { name: "Ask" })).toBeDisabled(); // nothing typed yet

    await userEvent.type(box, "Why is it multiplied?");
    await userEvent.click(within(panel).getByRole("button", { name: "Ask" }));
    expect(await screen.findByText("Thinking about your question…")).toBeInTheDocument();
    expect(s.posts("/questions")[0]!.body).toEqual({ question: "Why is it multiplied?", style: "free" });
    expect(screen.getByRole("button", { name: "Resume the lesson" })).toBeDisabled(); // not while it is being made

    // The server finishes the answer; the next poll picks it up.
    s.set(tutorSnapshot({ state: "answer_playing", resume_point: { segment_index: 0, offset_ms: 4500 }, answers: [tutorAnswer({ question: "Why is it multiplied?", display_text: "Because $$V = I R$$ says so." })] }));
    await waitFor(() => expect(screen.getByRole("article", { name: "Question: Why is it multiplied?" })).toHaveTextContent("Because"), { timeout: 4000 });
    const card = screen.getByRole("article", { name: "Question: Why is it multiplied?" });
    expect(card.querySelector(".katex")).not.toBeNull();
    await waitFor(() => expect(answerAudios.at(-1)?.plays).toEqual([ANSWER_AUDIO])); // starts by itself

    // Resume: the lesson continues in part 1 at 4.5 s, and the answer is silenced.
    await userEvent.click(screen.getByRole("button", { name: "Resume the lesson" }));
    await waitFor(() => expect(main.plays.at(-1)).toBe(SEG0));
    act(() => main.startPlaying(10));
    expect(main.currentTime).toBe(4.5);
    await waitFor(() => expect(answerAudios.at(-1)?.paused).toBe(true));
  });

  it("a quick action needs no typing", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 1, offset_ms: 2000 } }));
    s.on(`POST ${TUTOR}/questions`, () => jsonResponse(202, tutorSnapshot({ state: "answering", active_answer: 1, resume_point: { segment_index: 1, offset_ms: 2000 }, answers: [tutorAnswer({ status: "pending", question: "Please explain this part more simply." })] })));
    mount(s);
    await userEvent.click(await screen.findByRole("button", { name: "Explain it simpler" }));
    await waitFor(() => expect(s.posts("/questions")).toHaveLength(1));
    expect(s.posts("/questions")[0]!.body).toEqual({ style: "simpler" });
  });

  it("restores the open question box after a refresh, and Resume continues at the stored place", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 1, offset_ms: 2000 }, answers: [tutorAnswer({ question: "Earlier question" })] }));
    s.on(`POST ${TUTOR}/resume`, () => jsonResponse(200, { ...tutorSnapshot({ state: "playing" }), resume_at: { segment_index: 1, offset_ms: 2000 } }));
    mount(s);
    const panel = await screen.findByRole("region", { name: "Ask the tutor" });
    expect(panel).toHaveTextContent("paused at part 2, 0:02");
    expect(within(panel).getByRole("article", { name: "Question: Earlier question" })).toBeInTheDocument();
    await userEvent.click(within(panel).getByRole("button", { name: "Resume the lesson" }));
    await waitFor(() => expect(main.plays.at(-1)).toBe(SEG1));
    act(() => main.startPlaying(10));
    expect(main.currentTime).toBe(2);
  });

  it("the main play button also leaves the tutor (the lesson is never playing while the server says interrupted)", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 0, offset_ms: 1000 } }));
    s.on(`POST ${TUTOR}/resume`, () => jsonResponse(200, { ...tutorSnapshot(), resume_at: { segment_index: 0, offset_ms: 1000 } }));
    mount(s);
    await userEvent.click(await screen.findByRole("button", { name: "Listen to the lesson" }));
    await waitFor(() => expect(s.posts("/resume")).toHaveLength(1));
    await waitFor(() => expect(main.plays.at(-1)).toBe(SEG0));
  });

  it("measures questions in bytes, like the server (a Hindi letter is 3 bytes)", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 0, offset_ms: 0 } }));
    mount(s);
    const box = await screen.findByLabelText("Your question");
    fireEvent.change(box, { target: { value: "क".repeat(666) } }); // 1998 bytes
    expect(screen.getByRole("button", { name: "Ask" })).toBeEnabled();
    expect(screen.getByText("1998 of 2000 bytes")).toBeInTheDocument();
    fireEvent.change(box, { target: { value: "क".repeat(667) } }); // 2001 bytes
    expect(screen.getByRole("button", { name: "Ask" })).toBeDisabled();
    expect(screen.getByText(/Too long: 2001 of 2000 bytes/)).toBeInTheDocument();
    expect(box).toHaveAttribute("aria-invalid", "true");
  });

  it("says so when the tutor is busy, and shows the server's real state", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 0, offset_ms: 0 } }));
    s.on(`POST ${TUTOR}/questions`, () => jsonResponse(429, { error: { code: "rate_limited", message: "busy", retryable: true, request_id: "r" } }));
    mount(s);
    await userEvent.type(await screen.findByLabelText("Your question"), "Why?");
    await userEvent.click(screen.getByRole("button", { name: "Ask" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("The tutor is busy right now");
    expect(screen.getByLabelText("Your question")).toHaveValue("Why?"); // the typed question is not lost
  });

  it("a failed answer says so and lets the student ask again", async () => {
    const s = server(tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 0, offset_ms: 0 }, answers: [tutorAnswer({ status: "failed", error: "all providers down", display_text: "", spoken_text: "", audio_url: null })] }));
    mount(s);
    expect(await screen.findByText(/could not answer this one/)).toBeInTheDocument();
    expect(screen.queryByText(/all providers down/)).toBeNull(); // server internals are not shown
    expect(screen.getByLabelText("Your question")).toBeInTheDocument();
  });

  it("Cancel stops a running answer by interrupting again", async () => {
    const s = server(tutorSnapshot({ state: "answering", active_answer: 1, resume_point: { segment_index: 1, offset_ms: 700 }, answers: [tutorAnswer({ status: "pending", display_text: "", spoken_text: "", audio_url: null })] }));
    s.on(`POST ${TUTOR}/interrupt`, () => jsonResponse(200, tutorSnapshot({ state: "interrupted", resume_point: { segment_index: 1, offset_ms: 700 }, answers: [tutorAnswer({ status: "cancelled", display_text: "", spoken_text: "", audio_url: null })] })));
    mount(s);
    await userEvent.click(await screen.findByRole("button", { name: "Cancel" }));
    await waitFor(() => expect(s.posts("/interrupt")[0]?.body).toEqual({ segment_index: 1, offset_ms: 700 }));
    expect(await screen.findByLabelText("Your question")).toBeInTheDocument();
    expect(screen.getByText("Cancelled.")).toBeInTheDocument();
  });

  it("an answer's text is shown as text, never as markup", async () => {
    const s = server(tutorSnapshot({ state: "answer_playing", resume_point: { segment_index: 0, offset_ms: 0 }, answers: [tutorAnswer({ display_text: '<img src=x onerror="alert(1)"> and <script>alert(2)</script>', audio_url: null })] }));
    mount(s);
    const card = await screen.findByRole("article", { name: /Question: / });
    expect(card.querySelector("img")).toBeNull();
    expect(card.querySelector("script")).toBeNull();
    expect(card).toHaveTextContent('<img src=x onerror="alert(1)">');
  });

  it("an audio address that is not ours is never played", async () => {
    const s = server(tutorSnapshot({ state: "answer_playing", resume_point: { segment_index: 0, offset_ms: 0 }, answers: [tutorAnswer({ audio_url: "https://evil.example/a.wav" })] }));
    mount(s);
    await screen.findByRole("article", { name: /Question: / });
    expect(screen.queryByRole("button", { name: /Play the answer/ })).toBeNull();
    expect(answerAudios.every((a) => a.plays.length === 0)).toBe(true);
  });

  it("after the last part the server is told once, and a question about the whole lesson can be asked", async () => {
    const s = server(tutorSnapshot());
    s.on(`POST ${TUTOR}/segment-finished`, () => jsonResponse(200, tutorSnapshot({ state: "completed" })));
    s.on(`POST ${TUTOR}/questions`, () => jsonResponse(202, tutorSnapshot({ state: "answering", active_answer: 1, answers: [tutorAnswer({ status: "pending", about: null, display_text: "", spoken_text: "", audio_url: null })] })));
    mount(s);
    await listenAndPlay(1);
    act(() => main.finish()); // part 1 ends: part 2 starts by itself
    act(() => main.startPlaying(8));
    act(() => main.finish()); // part 2 ends: the lesson is finished
    await waitFor(() => expect(s.posts("/segment-finished")).toHaveLength(1));
    expect(s.posts("/segment-finished")[0]!.body).toEqual({ index: 1 });

    await userEvent.click(await screen.findByRole("button", { name: "Ask a question about this lesson" }));
    await userEvent.type(screen.getByLabelText("Your question"), "Summarise it");
    await userEvent.click(screen.getByRole("button", { name: "Ask" }));
    await waitFor(() => expect(s.posts("/questions")[0]?.body).toEqual({ question: "Summarise it", style: "free" }));
    expect(s.posts("/segment-finished")).toHaveLength(1); // not repeated
  });

  it("Ask is not available before anything has played", async () => {
    mount(server(tutorSnapshot()));
    const button = await screen.findByRole("button", { name: "Interrupt and ask a question" });
    expect(button).toBeDisabled();
  });
});
