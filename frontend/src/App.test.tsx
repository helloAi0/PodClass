import { act, render, screen } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import { App } from "./App";
import { jsonResponse, lesson } from "./test/fakes";

afterEach(() => {
  window.location.hash = "";
  vi.unstubAllGlobals();
});

describe("App routing", () => {
  it("opens on the input page", () => {
    render(<App />);
    expect(screen.getByRole("heading", { name: "Turn your notes into a lesson" })).toBeInTheDocument();
  });

  it("opens the lesson named in the URL (so a refresh restores it)", async () => {
    vi.stubGlobal("fetch", vi.fn(() => Promise.resolve(jsonResponse(200, lesson({ status: "completed", title: "Restored" })))));
    window.location.hash = "#/lesson/lsn_0123456789abcdef";
    render(<App />);
    expect(await screen.findByRole("heading", { name: "Restored" })).toBeInTheDocument();
  });

  it("follows the back button between pages", async () => {
    vi.stubGlobal("fetch", vi.fn(() => Promise.resolve(jsonResponse(200, lesson({ status: "completed", title: "T" })))));
    window.location.hash = "#/lesson/lsn_0123456789abcdef";
    render(<App />);
    await screen.findByRole("heading", { name: "T" });
    await act(async () => {
      window.location.hash = "";
      window.dispatchEvent(new HashChangeEvent("hashchange"));
    });
    expect(screen.getByRole("heading", { name: "Turn your notes into a lesson" })).toBeInTheDocument();
  });

  it("treats a malformed lesson id as the input page", () => {
    window.location.hash = "#/lesson/../../etc";
    render(<App />);
    expect(screen.getByRole("heading", { name: "Turn your notes into a lesson" })).toBeInTheDocument();
  });
});
