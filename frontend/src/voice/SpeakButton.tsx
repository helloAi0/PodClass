import { useEffect, useRef, useState } from "react";
import { ApiError, type ApiClient } from "../api/client";
import type { Language } from "../api/types";
import { MAX_RECORDING_SECONDS, useRecorder, type RecorderDeps } from "./useRecorder";

export interface SpeakButtonProps {
  api: ApiClient;
  /** The lesson's language; Hinglish is sent without a hint so the model decides. */
  language: Language;
  /** The transcript. It is only ever placed in the question box for the student to check and edit. */
  onText: (text: string) => void;
  disabled?: boolean;
  recorder?: RecorderDeps;
}

type Stage = "idle" | "listening" | "transcribing";

/** Hold the idea: record → transcript → editable question. Hidden when the server has no speech-to-text. */
export function SpeakButton({ api, language, onText, disabled = false, recorder }: SpeakButtonProps) {
  const [languages, setLanguages] = useState<readonly string[] | null>(null); // null = unknown or unavailable
  const [stage, setStage] = useState<Stage>("idle");
  const [message, setMessage] = useState<string | null>(null);
  const rec = useRecorder(recorder);
  const abort = useRef<AbortController | null>(null);

  useEffect(() => {
    const controller = new AbortController();
    api
      .getSpeechInput(controller.signal)
      .then((c) => setLanguages(c.available ? c.languages : null))
      .catch(() => setLanguages(null)); // an older server: no microphone button
    return () => controller.abort();
  }, [api]);

  useEffect(() => () => abort.current?.abort(), []);

  const hint = language === "en" || language === "hi" ? language : undefined;
  const supported = languages !== null && (hint === undefined || languages.includes(hint));

  async function finish() {
    setStage("transcribing");
    const wav = await rec.stop();
    if (wav === null) {
      setStage("idle");
      return;
    }
    const controller = new AbortController();
    abort.current = controller;
    try {
      const result = await api.transcribe(wav, hint, controller.signal);
      if (result.text.trim() === "") setMessage("Nothing was understood. Please try again, a little closer to the microphone.");
      else {
        setMessage("Check the words, fix any mistakes, then press Ask.");
        onText(result.text.trim());
      }
    } catch (e) {
      if (e instanceof DOMException && e.name === "AbortError") return;
      setMessage(e instanceof ApiError && e.code === "network" ? "Cannot reach the PodClass server." : "The words could not be read. You can type your question instead.");
    } finally {
      setStage("idle");
    }
  }

  // A recording never runs longer than the limit.
  useEffect(() => {
    if (stage === "listening" && rec.state.status === "recording" && rec.state.seconds >= MAX_RECORDING_SECONDS) void finish();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [stage, rec.state]);

  if (!supported) return null;

  const listening = stage === "listening";
  return (
    <div className="speak">
      <button
        type="button"
        className={listening ? "primary recording" : "secondary"}
        disabled={disabled || stage === "transcribing" || rec.state.status === "starting"}
        aria-pressed={listening}
        onClick={() => {
          setMessage(null);
          if (listening) void finish();
          else {
            void rec.start().then(() => setStage("listening"));
          }
        }}
      >
        {listening ? "■ Stop and use" : stage === "transcribing" ? "Reading your words…" : "🎙 Speak your question"}
      </button>
      {listening && (
        <>
          <span role="status" aria-live="polite" className="recording-indicator">
            ● Recording — {Math.floor(rec.state.status === "recording" ? rec.state.seconds : 0)} s
          </span>
          <button type="button" className="link-button" onClick={() => { rec.cancel(); setStage("idle"); }}>
            Cancel
          </button>
        </>
      )}
      <p className="muted">Your voice is turned into text on this server and is not saved.</p>
      {(message ?? rec.state.error) !== null && (
        <p role="status" className={rec.state.error !== null ? "error" : "muted"}>
          {rec.state.error ?? message}
        </p>
      )}
    </div>
  );
}
