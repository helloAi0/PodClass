import { afterEach, describe, expect, it } from "vitest";
import { DEFAULT_PREFERENCES, loadPreferences, savePreferences } from "./preferences";

afterEach(() => localStorage.clear());

describe("preferences", () => {
  it("falls back to the defaults when nothing is saved", () => {
    expect(loadPreferences()).toEqual(DEFAULT_PREFERENCES);
  });
  it("round-trips a saved choice", () => {
    savePreferences({ language: "hi", level: "school", voice: "hi-asha" });
    expect(loadPreferences()).toEqual({ language: "hi", level: "school", voice: "hi-asha" });
  });
  it("ignores damaged or hostile stored values", () => {
    localStorage.setItem("podclass.preferences.v1", "{not json");
    expect(loadPreferences()).toEqual(DEFAULT_PREFERENCES);
    localStorage.setItem("podclass.preferences.v1", JSON.stringify({ language: "xx", level: 5, voice: "<script>" }));
    expect(loadPreferences()).toEqual(DEFAULT_PREFERENCES);
  });
});
