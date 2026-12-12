import { describe, expect, it } from "vitest";
import { podcast, voicedPodcast } from "../test/fakes";
import { rolesOf, turnAt, turnStarts, voicedCount } from "./roles";

describe("podcast roles and timing", () => {
  it("lists the hosts of a 2- and a 3-host episode", () => {
    expect(rolesOf(2)).toEqual(["presenter", "expert"]);
    expect(rolesOf(3)).toEqual(["presenter", "expert", "student"]);
  });

  it("starts each turn after the earlier turns and a 0.4 s pause before it", () => {
    expect(turnStarts(voicedPodcast().turns)).toEqual([0, 2.4, 4.8, 7.2, 9.6, 12]);
  });

  it("finds the speaking turn; a pause belongs to the turn before it", () => {
    const p = voicedPodcast();
    expect(turnAt(p, 0)).toBe(0);
    expect(turnAt(p, 2.2)).toBe(0); // in the pause after turn 0
    expect(turnAt(p, 2.4)).toBe(1);
    expect(turnAt(p, 13.9)).toBe(5);
    expect(turnAt(p, 999)).toBe(5);
  });

  it("does not guess when the lengths are unknown", () => {
    expect(turnAt(podcast(), 3)).toBe(-1);
    expect(turnAt(podcast({ turns: [] }), 0)).toBe(-1);
  });

  it("counts the voiced turns", () => {
    expect(voicedCount(podcast())).toBe(0);
    expect(voicedCount(voicedPodcast())).toBe(6);
  });
});
