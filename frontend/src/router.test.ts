import { describe, expect, it } from "vitest";
import { lessonHash, parseHash, podcastHash, studioHash } from "./router";

describe("parseHash", () => {
  it("opens a lesson for a well-formed id", () => {
    expect(parseHash("#/lesson/lsn_0123456789abcdef")).toEqual({ page: "lesson", id: "lsn_0123456789abcdef" });
    expect(parseHash(lessonHash("lsn_0123456789abcdef"))).toEqual({ page: "lesson", id: "lsn_0123456789abcdef" });
  });
  it("falls back to the input page for anything else", () => {
    for (const hash of ["", "#", "#/", "#/lesson/", "#/lesson/x", "#/lesson/lsn_XYZ", "#/lesson/lsn_0123456789abcdef/x", "#/other", "#/podcast/x", "#/podcast/pod_XYZ", "#/podcast/pod_0123456789abcdef/x"]) {
      expect(parseHash(hash)).toEqual({ page: "new" });
    }
  });
  it("opens the podcast studio and a podcast", () => {
    expect(parseHash(studioHash)).toEqual({ page: "podcasts" });
    expect(parseHash("#/podcast/")).toEqual({ page: "podcasts" });
    expect(parseHash(podcastHash("pod_0123456789abcdef"))).toEqual({ page: "podcast", id: "pod_0123456789abcdef" });
  });
});
