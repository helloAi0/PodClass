import { useCallback, useEffect, useRef, useState } from "react";
import { encodeWav16k, peak, resampleTo16k, SPEECH_RATE } from "./wav";

/** The few parts of the browser's audio system that are used, so tests can supply their own. */
export interface RecorderContext {
  readonly sampleRate: number;
  /** Starts delivering microphone audio to `onChunk` (mono, in blocks) and returns a function that stops it. */
  capture(stream: MediaStream, onChunk: (samples: Float32Array) => void): () => void;
  close(): Promise<void>;
}
export interface RecorderDeps {
  getUserMedia?: (constraints: MediaStreamConstraints) => Promise<MediaStream>;
  createContext?: () => RecorderContext;
}

export const MAX_RECORDING_SECONDS = 30;
const MIN_SECONDS = 0.4;
const SILENCE_PEAK = 0.01;

export type RecorderState =
  | { status: "idle"; error: string | null }
  | { status: "starting"; error: null }
  | { status: "recording"; seconds: number; error: null };

/** ScriptProcessor is deprecated but works in every current browser; AudioWorklet needs a separate module file. */
function browserContext(): RecorderContext {
  const Ctor: typeof AudioContext | undefined = window.AudioContext ?? (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
  if (!Ctor) throw new Error("no audio");
  const context = new Ctor();
  return {
    sampleRate: context.sampleRate,
    capture(stream, onChunk) {
      const source = context.createMediaStreamSource(stream);
      const processor = context.createScriptProcessor(4096, 1, 1);
      processor.onaudioprocess = (e) => onChunk(new Float32Array(e.inputBuffer.getChannelData(0)));
      source.connect(processor);
      processor.connect(context.destination); // required for the processor to run; its output is silent
      return () => {
        processor.onaudioprocess = null;
        source.disconnect();
        processor.disconnect();
      };
    },
    close: () => context.close(),
  };
}

function problemWith(error: unknown): string {
  const name = error instanceof DOMException ? error.name : "";
  if (name === "NotAllowedError" || name === "SecurityError") return "The microphone is blocked. Allow it in the browser's address bar, then try again.";
  if (name === "NotFoundError" || name === "OverconstrainedError") return "No microphone was found.";
  if (name === "NotReadableError") return "The microphone is being used by another program.";
  return "Recording is not available in this browser.";
}

export interface UseRecorder {
  state: RecorderState;
  start(): Promise<void>;
  /** Stops and returns the recording as a 16 kHz WAV, or null (with `state.error` set) if nothing usable was heard. */
  stop(): Promise<Blob | null>;
  cancel(): void;
}

export function useRecorder(deps: RecorderDeps = {}): UseRecorder {
  const [state, setState] = useState<RecorderState>({ status: "idle", error: null });
  const live = useRef<{ stream: MediaStream; context: RecorderContext; stopCapture: () => void; chunks: Float32Array[]; timer: number; startedAt: number } | null>(null);

  const release = useCallback(() => {
    const l = live.current;
    live.current = null;
    if (!l) return;
    window.clearInterval(l.timer);
    l.stopCapture();
    l.stream.getTracks().forEach((t) => t.stop()); // turns the browser's recording indicator off
    void l.context.close().catch(() => undefined);
  }, []);

  useEffect(() => release, [release]);

  const start = useCallback(async () => {
    if (live.current) return;
    setState({ status: "starting", error: null });
    try {
      const getUserMedia = deps.getUserMedia ?? ((c: MediaStreamConstraints) => navigator.mediaDevices.getUserMedia(c));
      const stream = await getUserMedia({ audio: { channelCount: 1, echoCancellation: true, noiseSuppression: true } });
      const context = (deps.createContext ?? browserContext)();
      const chunks: Float32Array[] = [];
      const stopCapture = context.capture(stream, (c) => chunks.push(c));
      const startedAt = Date.now();
      const timer = window.setInterval(() => setState({ status: "recording", seconds: (Date.now() - startedAt) / 1000, error: null }), 250);
      live.current = { stream, context, stopCapture, chunks, timer, startedAt };
      setState({ status: "recording", seconds: 0, error: null });
    } catch (e) {
      release();
      setState({ status: "idle", error: problemWith(e) });
    }
  }, [deps.getUserMedia, deps.createContext, release]);

  const stop = useCallback(async () => {
    const l = live.current;
    if (!l) return null;
    const { chunks, context } = l;
    const rate = context.sampleRate;
    release();
    const samples = resampleTo16k(chunks, rate);
    if (samples.length < SPEECH_RATE * MIN_SECONDS) {
      setState({ status: "idle", error: "That was too short. Press the microphone and speak for a moment." });
      return null;
    }
    if (peak(samples) < SILENCE_PEAK) {
      setState({ status: "idle", error: "We heard nothing. Check that the right microphone is selected." });
      return null;
    }
    setState({ status: "idle", error: null });
    return encodeWav16k(samples);
  }, [release]);

  const cancel = useCallback(() => {
    release();
    setState({ status: "idle", error: null });
  }, [release]);

  return { state, start, stop, cancel };
}
