import { act, render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { afterEach, describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { jsonResponse } from "../test/fakes";
import { SpeakButton } from "./SpeakButton";
import type { RecorderContext, RecorderDeps } from "./useRecorder";

/** A microphone that delivers what the test pushes, at 48 kHz. */
function fakeMic() {
  let push: (s: Float32Array) => void = () => undefined;
  const stopped = { tracks: 0, context: false, capture: false };
  const stream = { getTracks: () => [{ stop: () => (stopped.tracks += 1) }] } as unknown as MediaStream;
  const context: RecorderContext = {
    sampleRate: 48000,
    capture(_s, onChunk) {
      push = onChunk;
      return () => {
        stopped.capture = true;
      };
    },
    close: () => {
      stopped.context = true;
      return Promise.resolve();
    },
  };
  const deps: RecorderDeps = { getUserMedia: vi.fn(() => Promise.resolve(stream)), createContext: () => context };
  return { deps, stopped, speak: (seconds: number, level = 0.3) => push(new Float32Array(Math.floor(48000 * seconds)).fill(level)) };
}

function setup(options: { available?: boolean; languages?: string[]; text?: string; transcribe?: () => Response; language?: "en" | "hi" | "hinglish" } = {}) {
  const calls: Array<{ method: string; url: string; body?: unknown }> = [];
  const fetchImpl = vi.fn((url: string, init?: RequestInit) => {
    const method = init?.method ?? "GET";
    calls.push({ method, url, body: init?.body });
    if (method === "GET") return Promise.resolve(jsonResponse(200, { available: options.available ?? true, languages: options.languages ?? ["en"] }));
    return Promise.resolve(
      options.transcribe ? options.transcribe() : jsonResponse(200, { text: options.text ?? "  what is voltage  ", language: "en", duration_ms: 1000 }),
    );
  });
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const mic = fakeMic();
  const onText = vi.fn();
  render(<SpeakButton api={api} language={options.language ?? "en"} onText={onText} recorder={mic.deps} />);
  return { calls, mic, onText };
}

afterEach(() => vi.useRealTimers());

describe("SpeakButton", () => {
  it("records, sends 16 kHz WAV with the language, and hands over trimmed text to be edited", async () => {
    const { calls, mic, onText } = setup();
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    expect(await screen.findByText(/Recording/)).toBeInTheDocument(); // a visible indicator while the microphone is open
    act(() => mic.speak(1.5));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    await waitFor(() => expect(onText).toHaveBeenCalledWith("what is voltage"));
    const post = calls.find((c) => c.method === "POST");
    expect(post?.url).toBe("/api/v1/stt?language=en");
    const wav = post?.body as Blob;
    expect(wav.size).toBe(44 + 24000 * 2); // 1.5 s at 16 kHz, 16-bit
    expect(screen.getByText(/Check the words/)).toBeInTheDocument();
    expect(mic.stopped).toEqual({ tracks: 1, context: true, capture: true }); // the microphone is released
  });

  it("is not shown when the server has no speech-to-text, or not for this language", async () => {
    setup({ available: false });
    await waitFor(() => expect(screen.queryByRole("button", { name: /Speak/ })).not.toBeInTheDocument());
  });

  it("is not shown for Hindi when the server only hears English", async () => {
    setup({ languages: ["en"], language: "hi" });
    await new Promise((r) => setTimeout(r, 20));
    expect(screen.queryByRole("button", { name: /Speak/ })).not.toBeInTheDocument();
  });

  it("sends no language hint for Hinglish", async () => {
    const { calls, mic } = setup({ languages: ["en", "hi"], language: "hinglish" });
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(1));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    await waitFor(() => expect(calls.some((c) => c.method === "POST")).toBe(true));
    expect(calls.find((c) => c.method === "POST")?.url).toBe("/api/v1/stt");
  });

  it("says so when nothing was heard, and sends nothing", async () => {
    const { calls, mic, onText } = setup();
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(1, 0));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    expect(await screen.findByText(/We heard nothing/)).toBeInTheDocument();
    expect(calls.some((c) => c.method === "POST")).toBe(false);
    expect(onText).not.toHaveBeenCalled();
  });

  it("says so when the recording is too short", async () => {
    const { mic } = setup();
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(0.1));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    expect(await screen.findByText(/too short/)).toBeInTheDocument();
  });

  it("says when the words were not understood, and does not touch the question", async () => {
    const { mic, onText } = setup({ text: "   " });
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(1));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    expect(await screen.findByText(/Nothing was understood/)).toBeInTheDocument();
    expect(onText).not.toHaveBeenCalled();
  });

  it("falls back to typing when the server fails", async () => {
    const { mic } = setup({ transcribe: () => jsonResponse(502, { error: { code: "provider_unavailable", message: "x", retryable: true } }) });
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(1));
    await userEvent.click(screen.getByRole("button", { name: /Stop and use/ }));
    expect(await screen.findByText(/type your question instead/)).toBeInTheDocument();
  });

  it("cancel throws the recording away and releases the microphone", async () => {
    const { calls, mic } = setup();
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    act(() => mic.speak(1));
    await userEvent.click(screen.getByRole("button", { name: "Cancel" }));
    expect(mic.stopped.tracks).toBe(1);
    expect(calls.some((c) => c.method === "POST")).toBe(false);
    expect(screen.getByRole("button", { name: /Speak your question/ })).toBeInTheDocument();
  });

  it("explains a blocked microphone in plain words", async () => {
    const calls: string[] = [];
    const fetchImpl = vi.fn((url: string) => {
      calls.push(url);
      return Promise.resolve(jsonResponse(200, { available: true, languages: ["en"] }));
    });
    const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
    const deps: RecorderDeps = { getUserMedia: () => Promise.reject(new DOMException("no", "NotAllowedError")) };
    render(<SpeakButton api={api} language="en" onText={() => undefined} recorder={deps} />);
    await userEvent.click(await screen.findByRole("button", { name: /Speak your question/ }));
    expect(await screen.findByText(/microphone is blocked/)).toBeInTheDocument();
  });
});
