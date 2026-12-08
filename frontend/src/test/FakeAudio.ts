import type { AudioLike } from "../player/PlayerController";

/** A scripted <audio>: tests call fire() to play the browser's part. */
export class FakeAudio implements AudioLike {
  src = "";
  currentTime = 0;
  duration = Number.NaN;
  playbackRate = 1;
  defaultPlaybackRate = 1;
  paused = true;
  ended = false;
  plays: string[] = [];
  rejectNextPlay: DOMException | null = null;
  private handlers = new Map<string, Set<() => void>>();

  play(): Promise<void> {
    if (this.rejectNextPlay) {
      const error = this.rejectNextPlay;
      this.rejectNextPlay = null;
      return Promise.reject(error);
    }
    this.paused = false;
    this.ended = false;
    this.plays.push(this.src);
    return Promise.resolve();
  }
  pause(): void {
    this.paused = true;
    this.fire("pause");
  }
  load(): void {}
  removeAttribute(name: string): void {
    if (name === "src") this.src = "";
  }
  addEventListener(type: string, listener: () => void): void {
    this.handlers.set(type, (this.handlers.get(type) ?? new Set()).add(listener));
  }
  removeEventListener(type: string, listener: () => void): void {
    this.handlers.get(type)?.delete(listener);
  }
  listenerCount(): number {
    return [...this.handlers.values()].reduce((n, s) => n + s.size, 0);
  }

  fire(type: string): void {
    for (const listener of [...(this.handlers.get(type) ?? [])]) listener();
  }
  /** The browser has loaded the part and starts to play. */
  startPlaying(duration = 10): void {
    this.duration = duration;
    this.paused = false;
    this.fire("loadedmetadata");
    this.fire("playing");
  }
  /** The part plays to its end. */
  finish(): void {
    this.currentTime = this.duration;
    this.paused = true;
    this.ended = true;
    this.fire("pause");
    this.fire("ended");
  }
}
