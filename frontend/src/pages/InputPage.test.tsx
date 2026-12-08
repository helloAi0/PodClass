import { render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { MemoryStore } from "../storage/memoryStore";
import { jsonResponse } from "../test/fakes";
import { InputPage, MAX_NOTES_CHARACTERS, countCharacters } from "./InputPage";

function setup(handler: () => Response | Promise<Response> = () => jsonResponse(202, { id: "lsn_0123456789abcdef", status: "generating" })) {
  const fetchImpl = vi.fn(() => Promise.resolve(handler()));
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const onCreated = vi.fn();
  render(<InputPage api={api} onCreated={onCreated} store={new MemoryStore()} />);
  return { fetchImpl, onCreated };
}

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
    const init = (fetchImpl.mock.calls[0] as unknown as [string, RequestInit])[1];
    expect(JSON.parse(String(init.body))).toEqual({ notes: "V = I R", language: "hinglish", level: "school" });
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
