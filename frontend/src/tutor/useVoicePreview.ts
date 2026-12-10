import { useCallback, useEffect, useRef, useState } from "react";
import type { ApiClient } from "../api/client";
import { ApiError } from "../api/client";
import type { AudioFactory } from "../player/usePlayer";
import type { AudioLike } from "../player/PlayerController";

export type PreviewStatus = "idle" | "loading" | "playing";

export interface VoicePreviewState {
  status: PreviewStatus;
  /** The voice being loaded or played. */
  voiceId: string | null;
  error: string | null;
}

const browserAudio: AudioFactory = () => new Audio();

/**
 * "Hear this voice": asks the server for the fixed sample sentence, plays it, and stops it when the
 * voice changes, when asked, or when the page goes away. One sound at a time.
 */
export function useVoicePreview(api: ApiClient, createAudio: AudioFactory = browserAudio) {
  const [state, setState] = useState<VoicePreviewState>({ status: "idle", voiceId: null, error: null });
  const audioRef = useRef<AudioLike | null>(null);
  const runRef = useRef(0); // a newer request makes older replies irrelevant
  const abortRef = useRef<AbortController | null>(null);

  const audio = useCallback((): AudioLike => {
    if (audioRef.current === null) {
      const created = createAudio();
      // one listener for the element's whole life: when the sentence ends the button goes back to "Hear"
      created.addEventListener("ended", () => setState({ status: "idle", voiceId: null, error: null }));
      audioRef.current = created;
    }
    return audioRef.current;
  }, [createAudio]);

  const stop = useCallback(() => {
    runRef.current += 1;
    abortRef.current?.abort();
    const a = audioRef.current;
    if (a) {
      a.pause();
      a.removeAttribute("src");
    }
    setState({ status: "idle", voiceId: null, error: null });
  }, []);

  const play = useCallback(
    async (voiceId: string) => {
      const run = ++runRef.current;
      abortRef.current?.abort();
      const abort = new AbortController();
      abortRef.current = abort;
      audioRef.current?.pause();
      setState({ status: "loading", voiceId, error: null });
      try {
        const preview = await api.previewVoice(voiceId, abort.signal);
        if (run !== runRef.current) return;
        const url = api.audioUrl(preview.audio_url);
        if (url === null) throw new ApiError(0, "bad_response", "the server sent an unusable audio address", false);
        const a = audio();
        a.src = url;
        await a.play();
        if (run !== runRef.current) return;
        setState({ status: "playing", voiceId, error: null });
      } catch (e) {
        if (run !== runRef.current || (e instanceof DOMException && e.name === "AbortError")) return;
        const message =
          e instanceof ApiError && e.code === "network"
            ? "Cannot reach the PodClass server."
            : e instanceof ApiError && e.status === 502
              ? "This server cannot speak that voice right now."
              : "Could not play the sample.";
        setState({ status: "idle", voiceId: null, error: message });
      }
    },
    [api, audio],
  );

  useEffect(
    () => () => {
      runRef.current += 1;
      abortRef.current?.abort();
      audioRef.current?.pause();
    },
    [],
  );

  return { state, play, stop };
}
