import { render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { MemoryStore } from "../storage/memoryStore";
import { FakeAudio } from "../test/FakeAudio";
import { jsonResponse } from "../test/fakes";
import { InputPage, MAX_NOTES_CHARACTERS, countCharacters } from "./InputPage";

const HASH = "a".repeat(64);
const VOICES = {
  voices: [
    { id: "en-maya", name: "Maya", language: "en", description: "warm", available: true },
    { id: "hi-asha", name: "Asha", language: "hi", description: "calm", available: true },
    { id: "hi-ravi", name: "Ravi", language: "hi", description: "steady", available: false },
  ],
  default_voice: { en: "en-maya", hi: "hi-asha" },
};

/** Voices answer GETs; everything else goes to the handler (lesson creation). */
function setup(
  handler: () => Response | Promise<Response> = () => jsonResponse(202, { id: "lsn_0123456789abcdef", status: "generating" }),
  voices: () => Response = () => jsonResponse(200, VOICES),
) {
  const fetchImpl = vi.fn((url: string, init?: RequestInit) => {
    if (init?.method === "POST") return Promise.resolve(handler());
    if (url.endsWith("/preview")) return Promise.resolve(jsonResponse(200, { voice: "hi-asha", audio_url: `/api/v1/audio/${HASH}.wav`, duration_ms: 2000 }));
    return Promise.resolve(voices());
  });
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const onCreated = vi.fn();
  const audio = new FakeAudio();
  render(
    <InputPage
      api={api}
      onCreated={onCreated}
      store={new MemoryStore()}
      createAudio={() => audio}
      initialPreferences={{ language: "en", level: "undergraduate", voice: "" }}
    />,
  );
  return { fetchImpl, onCreated, audio };
}

const postBody = (fetchImpl: ReturnType<typeof vi.fn>) => {
  const call = fetchImpl.mock.calls.find((c) => (c[1] as RequestInit | undefined)?.method === "POST") as unknown as [string, RequestInit];
  return JSON.parse(String(call[1].body)) as Record<string, unknown>;
};

describe("countCharacters", () => {
  it("counts Unicode characters, not UTF-16 units, and ignores surrounding space", () => {
    expect(countCharacters("  हिंदी  ")).toBe(5); // 5 code points
    expect(countCharacters("😀😀")).toBe(2); // 4 UTF-16 units
    expect(countCharacters("   ")).toBe(0);
  });
});

describe("InputPage", () => {
  it("keeps the button disabled until there is text", async () => {
    setup();
    const button = screen.getByRole("button", { name: "Create lesson" });
    expect(button).toBeDisabled();
    await userEvent.type(screen.getByLabelText("Your notes"), "Ohm's law");
    expect(button).toBeEnabled();
  });

  it("sends the notes with the chosen language and level, then reports the new lesson", async () => {
    const { fetchImpl, onCreated } = setup();
    await userEvent.type(screen.getByLabelText("Your notes"), "  V = I R  ");
    await userEvent.selectOptions(screen.getByLabelText("Language"), "hinglish");
    await userEvent.selectOptions(screen.getByLabelText("Level"), "school");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    await waitFor(() => expect(onCreated).toHaveBeenCalledWith("lsn_0123456789abcdef"));
    expect(postBody(fetchImpl)).toEqual({ notes: "V = I R", language: "hinglish", level: "school" });
  });

  it("offers only the voices of the chosen language, and sends the chosen one", async () => {
    const { fetchImpl, onCreated } = setup();
    const voice = await screen.findByLabelText("Voice");
    expect(screen.getByRole("option", { name: /Maya/ })).toBeInTheDocument();
    await userEvent.selectOptions(screen.getByLabelText("Language"), "hi");
    expect(screen.queryByRole("option", { name: /Maya/ })).not.toBeInTheDocument();
    expect(screen.getByRole("option", { name: /Ravi.*not available/ })).toBeDisabled();
    await userEvent.selectOptions(voice, "hi-asha");
    await userEvent.type(screen.getByLabelText("Your notes"), "x");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    await waitFor(() => expect(onCreated).toHaveBeenCalled());
    expect(postBody(fetchImpl)).toMatchObject({ language: "hi", voice: "hi-asha" });
  });

  it("plays the default voice's sample and can stop it", async () => {
    const { audio } = setup();
    await userEvent.selectOptions(await screen.findByLabelText("Language"), "hi");
    await userEvent.click(screen.getByRole("button", { name: "Hear Asha" }));
    await waitFor(() => expect(audio.plays).toEqual([`/api/v1/audio/${HASH}.wav`]));
    await userEvent.click(await screen.findByRole("button", { name: /Stop the Asha sample/ }));
    expect(audio.paused).toBe(true);
  });

  it("still creates lessons when the server has no voice list", async () => {
    const { fetchImpl, onCreated } = setup(undefined, () => jsonResponse(404, { error: { code: "not_found", message: "x", retryable: false } }));
    await userEvent.type(screen.getByLabelText("Your notes"), "x");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    await waitFor(() => expect(onCreated).toHaveBeenCalled());
    expect(screen.queryByLabelText("Voice")).not.toBeInTheDocument();
    expect(postBody(fetchImpl)).not.toHaveProperty("voice");
  });

  it("shows the live character count and blocks notes that are too long", async () => {
    setup();
    const box = screen.getByLabelText("Your notes");
    await userEvent.click(box);
    await userEvent.paste("a".repeat(MAX_NOTES_CHARACTERS + 1));
    expect(screen.getByText(/20,001 \/ 20,000 characters/)).toBeInTheDocument();
    expect(screen.getByText(/too long/)).toBeInTheDocument();
    expect(screen.getByRole("button", { name: "Create lesson" })).toBeDisabled();
  });

  it("shows a friendly message when the server is busy, and lets the user retry", async () => {
    setup(() => jsonResponse(429, { error: { code: "rate_limited", message: "queue full", retryable: true } }));
    await userEvent.type(screen.getByLabelText("Your notes"), "x");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("busy");
    expect(screen.getByRole("button", { name: "Create lesson" })).toBeEnabled();
  });

  it("shows the server's message for a bad request", async () => {
    setup(() => jsonResponse(400, { error: { code: "invalid_argument", message: "the notes are empty" } }));
    await userEvent.type(screen.getByLabelText("Your notes"), "x");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("the notes are empty");
  });

  it("explains when the server cannot be reached", async () => {
    const api = createApiClient({ fetchImpl: (() => Promise.reject(new TypeError("down"))) as typeof fetch });
    render(<InputPage api={api} onCreated={vi.fn()} store={new MemoryStore()} />);
    await userEvent.type(screen.getByLabelText("Your notes"), "x");
    await userEvent.click(screen.getByRole("button", { name: "Create lesson" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("Cannot reach the PodClass server");
  });
});
