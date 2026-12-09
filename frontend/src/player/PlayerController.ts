/**
 * Plays a lesson's segments one after another through ONE audio element.
 *
 * - Nothing plays until the user asks (browsers block autoplay): start() is called from a click.
 * - When a part ends, the next part that has audio starts by itself. If it is not made yet the
 *   player says "waiting" and continues the moment the part arrives.
 * - Parts without audio (text-only lessons) are skipped.
 * - Framework-free on purpose: the React hook only subscribes to it, and tests drive it with a
 *   fake audio element, so the queue rules are checked without a browser.
 */

/** The part of HTMLAudioElement that the controller uses. */
export interface AudioLike {
  src: string;
  currentTime: number;
  readonly duration: number;
  playbackRate: number;
  defaultPlaybackRate: number;
  readonly paused: boolean;
  readonly ended: boolean;
  play(): Promise<void>;
  pause(): void;
  load(): void;
  removeAttribute(name: string): void;
  addEventListener(type: string, listener: () => void): void;
  removeEventListener(type: string, listener: () => void): void;
}

export interface PlayableItem {
  index: number;
  url: string;
}

export type PlayerStatus = "idle" | "loading" | "playing" | "paused" | "waiting" | "finished" | "error";

export interface PlayerState {
  status: PlayerStatus;
  /** The segment index being played (or last played); null before the first start. */
  currentIndex: number | null;
  position: number; // seconds into the current part
  duration: number; // seconds; 0 until known
  rate: number;
  /** Number of parts that can be played so far. */
  available: number;
  error: string | null;
}

export const SPEEDS = [0.75, 1, 1.25, 1.5, 2] as const;
const RESTART_THRESHOLD_SECONDS = 3;
const EVENTS = ["ended", "timeupdate", "loadedmetadata", "durationchange", "playing", "pause", "waiting", "error"] as const;

export class PlayerController {
  private items: PlayableItem[] = [];
  private complete = false;
  private waitingAfter: number | null = null;
  private pendingSeek: number | null = null;
  private listeners = new Set<() => void>();
  private attached = false;
  private state: PlayerState = {
    status: "idle",
    currentIndex: null,
    position: 0,
    duration: 0,
    rate: 1,
    available: 0,
    error: null,
  };
  private readonly handlers: Record<(typeof EVENTS)[number], () => void>;

  constructor(private readonly audio: AudioLike) {
    audio.defaultPlaybackRate = 1;
    this.handlers = {
      ended: () => this.onEnded(),
      timeupdate: () => this.sync(),
      loadedmetadata: () => {
        if (this.pendingSeek !== null) {
          // "Continue": jump to the saved second, but never to the very end of the part.
          const limit = Number.isFinite(this.audio.duration) ? Math.max(0, this.audio.duration - 0.5) : this.pendingSeek;
          this.audio.currentTime = Math.min(this.pendingSeek, limit);
          this.pendingSeek = null;
        }
        this.sync();
      },
      durationchange: () => this.sync(),
      playing: () => this.set({ status: "playing", error: null, ...this.timing() }),
      pause: () => {
        // The element also fires "pause" right before "ended"; that is not a user pause.
        if (this.audio.ended || this.state.status === "waiting" || this.state.status === "finished") return;
        if (this.state.status === "playing" || this.state.status === "loading") this.set({ status: "paused" });
      },
      waiting: () => {
        if (this.state.status === "playing") this.set({ status: "loading" });
      },
      error: () => this.set({ status: "error", error: "This part's audio could not be played." }),
    };
    this.attach();
  }

  /** Listens to the audio element. Idempotent; React StrictMode detaches and re-attaches in development. */
  attach(): void {
    if (this.attached) return;
    this.attached = true;
    for (const name of EVENTS) this.audio.addEventListener(name, this.handlers[name]);
  }

  // ---- React integration (useSyncExternalStore) -------------------------------------------
  subscribe = (listener: () => void): (() => void) => {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  };
  getState = (): PlayerState => this.state;

  // ---- what the lesson offers --------------------------------------------------------------
  /** Called whenever segments arrive. `complete` = the lesson will not get more parts. */
  setPlaylist(items: readonly PlayableItem[], complete: boolean): void {
    this.items = [...items].sort((a, b) => a.index - b.index);
    this.complete = complete;
    this.set({ available: this.items.length });
    if (this.state.status === "waiting" && this.waitingAfter !== null) {
      const next = this.items.find((item) => item.index > this.waitingAfter!);
      if (next) this.playItem(next);
      else if (complete) this.set({ status: "finished" });
    }
  }

  // ---- user actions ------------------------------------------------------------------------
  /** First click on "Listen" (or "play from here" on a card). */
  start(fromIndex?: number, atSeconds?: number): void {
    const item =
      fromIndex === undefined
        ? (this.items.find((i) => i.index === this.state.currentIndex) ?? this.items[0])
        : this.items.find((i) => i.index >= fromIndex);
    if (item) {
      this.playItem(item, atSeconds);
    } else if (fromIndex !== undefined && !this.complete) {
      // The part to continue with is not made yet (an interrupt while "waiting"): wait for it.
      this.audio.pause();
      this.waitingAfter = fromIndex - 1;
      this.pendingSeek = null;
      this.set({ status: "waiting" });
    }
  }

  /**
   * Where the listener is right now, for an interrupt: the part and the second in it.
   * While waiting for a part that is not made yet, that part at second 0. null if nothing
   * has played yet or the lesson has finished.
   */
  place(): { index: number; seconds: number } | null {
    if (this.state.status === "waiting" && this.waitingAfter !== null) {
      return { index: this.waitingAfter + 1, seconds: 0 };
    }
    if (this.state.currentIndex === null || this.state.status === "finished" || this.state.status === "idle") return null;
    return { index: this.state.currentIndex, seconds: this.audio.currentTime || 0 };
  }

  /** Stops the sound now (not a toggle). Safe to call when nothing plays. */
  pause(): void {
    switch (this.state.status) {
      case "playing":
      case "loading":
        this.audio.pause();
        this.set({ status: "paused" });
        break;
      case "waiting":
        this.set({ status: "paused" });
        break;
      default:
        break;
    }
  }

  /** Play/pause button. */
  toggle(): void {
    switch (this.state.status) {
      case "idle":
      case "error":
        this.start(this.state.currentIndex ?? undefined);
        break;
      case "finished":
        this.start(this.items[0]?.index);
        break;
      case "playing":
      case "loading":
        this.audio.pause();
        this.set({ status: "paused" });
        break;
      case "paused":
        if (this.audio.ended) this.advance();
        else void this.run(this.audio.play());
        break;
      case "waiting":
        this.set({ status: "paused" }); // stop auto-continuing; resume with play
        break;
    }
  }

  seek(seconds: number): void {
    const duration = this.audio.duration;
    if (!Number.isFinite(duration) || this.state.currentIndex === null) return;
    this.audio.currentTime = Math.min(Math.max(0, seconds), duration);
    this.sync();
  }

  setRate(rate: number): void {
    this.audio.defaultPlaybackRate = rate; // survives loading the next part
    this.audio.playbackRate = rate;
    this.set({ rate });
  }

  next(): void {
    const current = this.state.currentIndex;
    const item = this.items.find((i) => current === null || i.index > current);
    if (item) this.playItem(item);
  }

  /** Restarts the current part if it has played for a few seconds, else goes to the one before. */
  previous(): void {
    const current = this.state.currentIndex;
    if (current === null) return;
    if (this.audio.currentTime > RESTART_THRESHOLD_SECONDS) {
      this.seek(0);
      return;
    }
    const before = [...this.items].reverse().find((i) => i.index < current);
    const item = before ?? this.items.find((i) => i.index === current);
    if (item) this.playItem(item);
  }

  /** Stops the sound and stops listening (page closed or lesson changed). attach() undoes it. */
  detach(): void {
    if (!this.attached) return;
    this.attached = false;
    for (const name of EVENTS) this.audio.removeEventListener(name, this.handlers[name]);
    this.audio.pause();
    this.audio.removeAttribute("src");
    this.audio.load();
    this.state = { ...this.state, status: "idle", currentIndex: null, position: 0, duration: 0, error: null };
    this.waitingAfter = null;
  }

  // ---- internals ---------------------------------------------------------------------------
  private playItem(item: PlayableItem, atSeconds?: number): void {
    this.waitingAfter = null;
    this.pendingSeek = atSeconds !== undefined && atSeconds > 0 ? atSeconds : null;
    this.audio.src = item.url;
    this.audio.playbackRate = this.state.rate;
    this.set({ status: "loading", currentIndex: item.index, position: 0, duration: 0, error: null });
    void this.run(this.audio.play());
  }

  /** A part ended on its own, or play was pressed after the last part ended. */
  private onEnded(): void {
    if (this.state.status === "paused") return; // ended while paused: advance when the user presses play
    this.advance();
  }

  private advance(): void {
    const current = this.state.currentIndex;
    const next = this.items.find((i) => current === null || i.index > current);
    if (next) {
      this.playItem(next);
    } else if (this.complete) {
      this.set({ status: "finished", ...this.timing() });
    } else {
      this.waitingAfter = current;
      this.set({ status: "waiting" });
    }
  }

  private async run(started: Promise<void>): Promise<void> {
    try {
      await started;
    } catch (cause) {
      if (!this.attached) return;
      // Switching sources interrupts an earlier play() with an AbortError: not a failure.
      if (cause instanceof DOMException && cause.name === "AbortError") return;
      if (cause instanceof DOMException && cause.name === "NotAllowedError") {
        this.set({ status: "paused" });
        return;
      }
      this.set({ status: "error", error: "This part's audio could not be played." });
    }
  }

  private timing(): Pick<PlayerState, "position" | "duration"> {
    const duration = this.audio.duration;
    return { position: this.audio.currentTime || 0, duration: Number.isFinite(duration) ? duration : 0 };
  }

  private sync(): void {
    this.set(this.timing());
  }

  private set(patch: Partial<PlayerState>): void {
    if (!this.attached) return;
    const next = { ...this.state, ...patch };
    if ((Object.keys(next) as Array<keyof PlayerState>).every((k) => next[k] === this.state[k])) return;
    this.state = next;
    for (const listener of [...this.listeners]) listener();
  }
}
