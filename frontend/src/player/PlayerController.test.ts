import { beforeEach, describe, expect, it } from "vitest";
import { FakeAudio } from "../test/FakeAudio";
import { PlayerController, type PlayableItem } from "./PlayerController";

const item = (index: number): PlayableItem => ({ index, url: `/audio/${index}.wav` });
const flush = () => new Promise((resolve) => setTimeout(resolve, 0));

let audio: FakeAudio;
let player: PlayerController;

beforeEach(() => {
  audio = new FakeAudio();
  player = new PlayerController(audio);
});

describe("PlayerController", () => {
  it("plays nothing until it is asked to (no autoplay)", () => {
    player.setPlaylist([item(0), item(1)], false);
    expect(audio.plays).toEqual([]);
    expect(player.getState()).toMatchObject({ status: "idle", currentIndex: null, available: 2 });
  });

  it("starts with the first part, then moves on by itself, then finishes", async () => {
    player.setPlaylist([item(0), item(1)], true);
    player.start();
    await flush();
    expect(audio.plays).toEqual(["/audio/0.wav"]);
    expect(player.getState()).toMatchObject({ status: "loading", currentIndex: 0 });
    audio.startPlaying(5);
    expect(player.getState()).toMatchObject({ status: "playing", duration: 5 });

    audio.finish();
    expect(audio.src).toBe("/audio/1.wav");
    expect(player.getState().currentIndex).toBe(1);
    audio.startPlaying(7);
    audio.finish();
    expect(player.getState()).toMatchObject({ status: "finished", currentIndex: 1 });
    expect(audio.plays).toEqual(["/audio/0.wav", "/audio/1.wav"]);
  });

  it("waits for a part that is not made yet and continues the moment it arrives", () => {
    player.setPlaylist([item(0)], false);
    player.start();
    audio.startPlaying();
    audio.finish();
    expect(player.getState().status).toBe("waiting");
    expect(audio.plays).toHaveLength(1);

    player.setPlaylist([item(0), item(1)], false);
    expect(audio.src).toBe("/audio/1.wav");
    expect(player.getState()).toMatchObject({ status: "loading", currentIndex: 1 });
  });

  it("finishes if the lesson completes while it waits", () => {
    player.setPlaylist([item(0)], false);
    player.start();
    audio.startPlaying();
    audio.finish();
    player.setPlaylist([item(0)], true);
    expect(player.getState().status).toBe("finished");
  });

  it("skips parts that have no audio (they are simply not in the playlist)", () => {
    player.setPlaylist([item(0), item(2)], true); // part 1 is text only
    player.start();
    audio.startPlaying();
    audio.finish();
    expect(audio.src).toBe("/audio/2.wav");
  });

  it("pauses and resumes the same part without reloading it", () => {
    player.setPlaylist([item(0)], true);
    player.start();
    audio.startPlaying();
    audio.currentTime = 2;
    player.toggle();
    expect(player.getState().status).toBe("paused");
    expect(audio.paused).toBe(true);
    player.toggle();
    expect(audio.plays).toEqual(["/audio/0.wav", "/audio/0.wav"]);
    expect(audio.currentTime).toBe(2); // position kept
  });

  it("a pause fired just before 'ended' is not treated as a user pause", () => {
    player.setPlaylist([item(0), item(1)], true);
    player.start();
    audio.startPlaying();
    audio.finish(); // fires pause then ended
    expect(player.getState().currentIndex).toBe(1);
  });

  it("seeks within the part and clamps to its length", () => {
    player.setPlaylist([item(0)], true);
    player.start();
    audio.startPlaying(10);
    player.seek(4);
    expect(audio.currentTime).toBe(4);
    expect(player.getState().position).toBe(4);
    player.seek(99);
    expect(audio.currentTime).toBe(10);
    player.seek(-5);
    expect(audio.currentTime).toBe(0);
  });

  it("ignores seek before anything is loaded", () => {
    player.setPlaylist([item(0)], true);
    player.seek(3);
    expect(audio.currentTime).toBe(0);
  });

  it("keeps the chosen speed for later parts", () => {
    player.setPlaylist([item(0), item(1)], true);
    player.setRate(1.5);
    player.start();
    expect(audio.playbackRate).toBe(1.5);
    audio.startPlaying();
    audio.finish();
    expect(audio.playbackRate).toBe(1.5);
    expect(audio.defaultPlaybackRate).toBe(1.5);
    expect(player.getState().rate).toBe(1.5);
  });

  it("next and previous move between parts; previous restarts a part that has played a while", () => {
    player.setPlaylist([item(0), item(1), item(2)], true);
    player.start(1);
    audio.startPlaying(10);
    expect(player.getState().currentIndex).toBe(1);
    player.next();
    expect(player.getState().currentIndex).toBe(2);
    audio.startPlaying(10);
    audio.currentTime = 6;
    player.previous();
    expect(player.getState().currentIndex).toBe(2); // restarted, not moved
    expect(audio.currentTime).toBe(0);
    player.previous();
    expect(player.getState().currentIndex).toBe(1);
    player.next();
    player.next(); // already last: nothing happens
    expect(player.getState().currentIndex).toBe(2);
  });

  it("continues from a saved position: the seek happens when the part's length is known", () => {
    player.setPlaylist([item(0), item(1)], true);
    player.start(1, 41);
    expect(audio.src).toBe("/audio/1.wav");
    expect(audio.currentTime).toBe(0); // nothing is loaded yet
    audio.startPlaying(60);
    expect(audio.currentTime).toBe(41);
    expect(player.getState().position).toBe(41);
  });

  it("never resumes at the very end of a part", () => {
    player.setPlaylist([item(0)], true);
    player.start(0, 99);
    audio.startPlaying(10);
    expect(audio.currentTime).toBe(9.5);
  });

  it("a normal start does not reuse an old seek", () => {
    player.setPlaylist([item(0), item(1)], true);
    player.start(0, 5);
    player.next(); // before the first part loaded
    audio.startPlaying(10);
    expect(audio.currentTime).toBe(0);
  });

  it("starts from a chosen part", () => {
    player.setPlaylist([item(0), item(1), item(2)], true);
    player.start(2);
    expect(audio.src).toBe("/audio/2.wav");
  });

  it("play after the last part finished starts the lesson again", () => {
    player.setPlaylist([item(0)], true);
    player.start();
    audio.startPlaying();
    audio.finish();
    expect(player.getState().status).toBe("finished");
    player.toggle();
    expect(player.getState()).toMatchObject({ status: "loading", currentIndex: 0 });
  });

  it("reports a playback error and can retry", async () => {
    player.setPlaylist([item(0)], true);
    player.start();
    audio.fire("error");
    expect(player.getState()).toMatchObject({ status: "error", error: expect.stringContaining("could not be played") });
    player.toggle();
    await flush();
    expect(player.getState().status).toBe("loading");
    expect(player.getState().error).toBeNull();
  });

  it("treats a blocked autoplay as paused, not as an error", async () => {
    player.setPlaylist([item(0)], true);
    audio.rejectNextPlay = new DOMException("blocked", "NotAllowedError");
    player.start();
    await flush();
    expect(player.getState().status).toBe("paused");
  });

  it("ignores the AbortError caused by switching parts quickly", async () => {
    player.setPlaylist([item(0), item(1)], true);
    audio.rejectNextPlay = new DOMException("interrupted", "AbortError");
    player.start();
    await flush();
    expect(player.getState().status).toBe("loading");
  });

  it("pausing while waiting stops the auto-continue until the user presses play", () => {
    player.setPlaylist([item(0)], false);
    player.start();
    audio.startPlaying();
    audio.finish();
    expect(player.getState().status).toBe("waiting");
    player.toggle();
    expect(player.getState().status).toBe("paused");
    player.setPlaylist([item(0), item(1)], false); // part 1 arrives
    expect(audio.plays).toHaveLength(1); // still silent
    player.toggle(); // press play: continue with the new part
    expect(audio.src).toBe("/audio/1.wav");
  });

  it("notifies subscribers only when something changed, and stops after unsubscribe", () => {
    let calls = 0;
    const unsubscribe = player.subscribe(() => calls++);
    player.setPlaylist([item(0)], true);
    const afterFirst = calls;
    player.setPlaylist([item(0)], true); // same availability: no change
    expect(calls).toBe(afterFirst);
    unsubscribe();
    player.start();
    expect(calls).toBe(afterFirst);
  });

  it("detach stops the sound, removes every listener and ignores later events; attach resumes listening", () => {
    player.setPlaylist([item(0)], true);
    player.start();
    audio.startPlaying();
    expect(audio.listenerCount()).toBeGreaterThan(0);
    player.detach();
    expect(audio.paused).toBe(true);
    expect(audio.src).toBe("");
    expect(audio.listenerCount()).toBe(0);
    expect(player.getState()).toMatchObject({ status: "idle", currentIndex: null });
    player.detach(); // safe twice
    audio.fire("error"); // nobody listens
    expect(player.getState().status).toBe("idle");
    player.attach();
    player.attach(); // idempotent
    expect(audio.listenerCount()).toBe(8);
    player.start();
    expect(audio.src).toBe("/audio/0.wav");
  });
});

describe("PlayerController: interrupting", () => {
  it("place() is the part and the second now; pause() stops at once and is not a toggle", async () => {
    player.setPlaylist([item(0), item(1)], true);
    expect(player.place()).toBeNull(); // nothing played yet
    player.start(1);
    await flush();
    audio.startPlaying(10);
    audio.currentTime = 4.25;
    expect(player.place()).toEqual({ index: 1, seconds: 4.25 });
    player.pause();
    expect(audio.paused).toBe(true);
    expect(player.getState().status).toBe("paused");
    player.pause(); // again: nothing changes
    expect(player.getState().status).toBe("paused");
    expect(player.place()).toEqual({ index: 1, seconds: 4.25 }); // still the same place
  });

  it("while waiting for a part that is not made yet, the place is that part at second 0", async () => {
    player.setPlaylist([item(0)], false);
    player.start();
    await flush();
    audio.startPlaying(5);
    audio.finish();
    expect(player.getState().status).toBe("waiting");
    expect(player.place()).toEqual({ index: 1, seconds: 0 });
    player.pause();
    expect(player.getState().status).toBe("paused");
  });

  it("is silent after the lesson finished: there is no place to interrupt", async () => {
    player.setPlaylist([item(0)], true);
    player.start();
    await flush();
    audio.startPlaying(5);
    audio.finish();
    expect(player.getState().status).toBe("finished");
    expect(player.place()).toBeNull();
  });

  it("start(part) for a part that does not exist yet waits for it and plays it when it arrives", async () => {
    player.setPlaylist([item(0)], false);
    player.start(1, 3);
    expect(player.getState().status).toBe("waiting");
    expect(audio.plays).toEqual([]);
    expect(player.place()).toEqual({ index: 1, seconds: 0 });
    player.setPlaylist([item(0), item(1)], false);
    await flush();
    expect(audio.plays).toEqual(["/audio/1.wav"]);
  });
});
