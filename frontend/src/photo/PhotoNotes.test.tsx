import { render, screen, waitFor } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it, vi } from "vitest";
import { createApiClient } from "../api/client";
import { jsonResponse } from "../test/fakes";
import { PhotoNotes } from "./PhotoNotes";

const ID = "img_0123456789abcdef";
const UPLOAD = { id: ID, format: "jpeg", width: 640, height: 480, bytes: 10, exif_orientation: 6, removed_bytes: 3 };
const OCR = {
  image: ID,
  engine: "scripted",
  needs_review_count: 1,
  blocks: [
    { kind: "text", text: "Ohm's law", confidence: 0.95, needs_review: false },
    { kind: "math", text: "V = I R", confidence: 1, needs_review: true },
  ],
};

function setup(routes: { upload?: () => Response; ocr?: () => Response } = {}) {
  const calls: Array<{ method: string; url: string; body?: unknown; headers?: unknown }> = [];
  const fetchImpl = vi.fn((url: string, init?: RequestInit) => {
    const method = init?.method ?? "GET";
    calls.push({ method, url, body: init?.body, headers: init?.headers });
    if (method === "POST" && url.endsWith("/api/v1/images")) return Promise.resolve((routes.upload ?? (() => jsonResponse(201, UPLOAD)))());
    if (method === "POST" && url.includes("/ocr")) return Promise.resolve((routes.ocr ?? (() => jsonResponse(200, OCR)))());
    if (method === "DELETE") return Promise.resolve(new Response(null, { status: 204 }));
    return Promise.resolve(jsonResponse(404, { error: { code: "not_found", message: "x", retryable: false } }));
  });
  const api = createApiClient({ fetchImpl: fetchImpl as unknown as typeof fetch });
  const onText = vi.fn();
  const view = render(<PhotoNotes api={api} language="hi" onText={onText} />);
  return { calls, onText, view };
}

const jpeg = (bytes = 10) => new File([new Uint8Array(bytes)], "notes.jpg", { type: "image/jpeg" });

describe("PhotoNotes", () => {
  it("uploads, reads with the phone's orientation and the language, and shows the review", async () => {
    const { calls } = setup();
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    expect(await screen.findByRole("heading", { name: "Check the text from your photo" })).toBeInTheDocument();
    const upload = calls.find((c) => c.method === "POST" && c.url.endsWith("/api/v1/images"));
    expect(upload?.headers).toEqual({ "Content-Type": "image/jpeg" });
    const read = calls.find((c) => c.url.includes("/ocr"));
    expect(read?.url).toBe(`/api/v1/images/${ID}/ocr?orientation=6`);
    expect(JSON.parse(String(read?.body))).toEqual({ language: "hi" });
  });

  it("hands over only checked text and deletes the photo", async () => {
    const { calls, onText } = setup();
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    await userEvent.click(await screen.findByLabelText("I checked part 2 (equation)"));
    await userEvent.click(screen.getByRole("button", { name: "Use this text" }));
    expect(onText).toHaveBeenCalledWith("Ohm's law\n\n$$V = I R$$");
    await waitFor(() => expect(calls.some((c) => c.method === "DELETE" && c.url === `/api/v1/images/${ID}`)).toBe(true));
    expect(screen.getByLabelText("Or add a photo of a page")).toBeInTheDocument(); // back to the start
  });

  it("discarding deletes the photo and hands over nothing", async () => {
    const { calls, onText } = setup();
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    await userEvent.click(await screen.findByRole("button", { name: "Discard photo" }));
    expect(onText).not.toHaveBeenCalled();
    await waitFor(() => expect(calls.some((c) => c.method === "DELETE")).toBe(true));
  });

  it("refuses files that are not JPEG or PNG, or are too large, without any request", async () => {
    const { calls } = setup();
    const input = screen.getByLabelText("Or add a photo of a page");
    await userEvent.upload(input, new File(["x"], "a.heic", { type: "image/heic" }), { applyAccept: false });
    expect(await screen.findByRole("alert")).toHaveTextContent("JPEG or PNG");
    await userEvent.upload(input, new File([new Uint8Array(8 * 1024 * 1024 + 1)], "big.jpg", { type: "image/jpeg" }));
    expect(screen.getByRole("alert")).toHaveTextContent("larger than 8 MB");
    expect(calls).toEqual([]);
  });

  it("says plainly when the server has no model that can read photos, and cleans up", async () => {
    const { calls } = setup({ ocr: () => jsonResponse(503, { error: { code: "provider_unavailable", message: "none", retryable: false } }) });
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    expect(await screen.findByRole("alert")).toHaveTextContent("Gemini key");
    await waitFor(() => expect(calls.some((c) => c.method === "DELETE")).toBe(true));
  });

  it("shows the server's message when the upload itself is refused", async () => {
    setup({ upload: () => jsonResponse(400, { error: { code: "invalid_argument", message: "This is not a JPEG or PNG image.", retryable: false } }) });
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    expect(await screen.findByRole("alert")).toHaveTextContent("not a JPEG or PNG");
  });

  it("deletes a photo that is still stored when the page is left", async () => {
    const { calls, view } = setup();
    await userEvent.upload(screen.getByLabelText("Or add a photo of a page"), jpeg());
    await screen.findByRole("heading", { name: "Check the text from your photo" });
    view.unmount();
    await waitFor(() => expect(calls.some((c) => c.method === "DELETE")).toBe(true));
  });
});
