import { SPEEDS, type PlayerController, type PlayerState } from "./PlayerController";

export function formatTime(seconds: number): string {
  const whole = Math.max(0, Math.floor(Number.isFinite(seconds) ? seconds : 0));
  return `${Math.floor(whole / 60)}:${String(whole % 60).padStart(2, "0")}`;
}

const STATUS_TEXT: Partial<Record<PlayerState["status"], string>> = {
  loading: "Loading audio…",
  waiting: "Waiting for the next part…",
  finished: "Finished",
  error: "Audio problem",
};

export interface PlayerBarProps {
  state: PlayerState;
  controller: PlayerController;
  partCount: number | null; // known only when the lesson is complete
  /** Where the listener stopped last time; offered before the first play. */
  resume?: { part: number; seconds: number } | null;
  /** Replaces the play/pause button's action (the page uses it to leave the tutor first). */
  onPlayPause?: () => void;
  /** Shows an "Ask" button that interrupts the lesson; undefined hides it. */
  onInterrupt?: () => void;
  interruptDisabled?: boolean;
}

/** Fixed to the bottom of the screen: the controls stay reachable while the lesson scrolls. */
export function PlayerBar({ state, controller, partCount, resume = null, onPlayPause, onInterrupt, interruptDisabled = false }: PlayerBarProps) {
  if (state.available === 0) return null;
  const idle = state.status === "idle";
  const playing = state.status === "playing" || state.status === "loading";
  const label = idle ? "Listen" : playing ? "Pause" : state.status === "finished" ? "Listen again" : "Play";
  const status = STATUS_TEXT[state.status];

  return (
    <div className="player-bar" role="region" aria-label="Audio player">
      <div className="player-main">
        <button className="primary play" onClick={() => (onPlayPause ? onPlayPause() : controller.toggle())} aria-label={idle ? "Listen to the lesson" : label}>
          {playing ? "⏸" : "▶"} <span>{label}</span>
        </button>
        {idle && resume !== null && (
          <button onClick={() => controller.start(resume.part, resume.seconds)}>
            Continue from part {resume.part + 1} ({formatTime(resume.seconds)})
          </button>
        )}
        {!idle && (
          <>
            <button onClick={() => controller.previous()} aria-label="Previous part">
              ⏮
            </button>
            <button onClick={() => controller.next()} aria-label="Next part">
              ⏭
            </button>
          </>
        )}
        {onInterrupt !== undefined && (
          <button onClick={onInterrupt} disabled={interruptDisabled} aria-label="Interrupt and ask a question">
            ✋ <span>Ask</span>
          </button>
        )}
        <label className="speed">
          <span className="visually-hidden">Speed</span>
          <select value={state.rate} onChange={(e) => controller.setRate(Number(e.target.value))} aria-label="Playback speed">
            {SPEEDS.map((s) => (
              <option key={s} value={s}>
                {s}×
              </option>
            ))}
          </select>
        </label>
      </div>
      {!idle && (
        <div className="player-seek">
          <span className="time" aria-hidden="true">
            {formatTime(state.position)}
          </span>
          <input
            type="range"
            min={0}
            max={Math.max(1, Math.round(state.duration * 10))}
            value={Math.round(state.position * 10)}
            onChange={(e) => controller.seek(Number(e.target.value) / 10)}
            disabled={state.duration === 0}
            aria-label="Position in this part"
            aria-valuetext={`${formatTime(state.position)} of ${formatTime(state.duration)}`}
          />
          <span className="time" aria-hidden="true">
            {formatTime(state.duration)}
          </span>
        </div>
      )}
      <p className="player-status" role="status" aria-label="Player status" aria-live="polite">
        {state.currentIndex !== null && `Part ${state.currentIndex + 1}${partCount !== null ? ` of ${partCount}` : ""}`}
        {status && ` · ${status}`}
        {state.error !== null && ` — ${state.error}`}
      </p>
    </div>
  );
}
