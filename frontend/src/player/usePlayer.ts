import { useEffect, useMemo, useState, useSyncExternalStore } from "react";
import type { ApiClient } from "../api/client";
import type { Segment } from "../api/types";
import { PlayerController, type AudioLike, type PlayableItem, type PlayerState } from "./PlayerController";

export type AudioFactory = () => AudioLike;
const browserAudio: AudioFactory = () => {
  const audio = new Audio();
  audio.preload = "auto";
  return audio;
};

/**
 * One controller per lesson page. `complete` = the lesson will get no more parts, so the player
 * may say "finished" instead of "waiting".
 */
export function usePlayer(
  api: ApiClient,
  segments: readonly Segment[],
  complete: boolean,
  createAudio: AudioFactory = browserAudio,
): { state: PlayerState; controller: PlayerController } {
  const [controller] = useState(() => new PlayerController(createAudio()));

  useEffect(() => {
    controller.attach();
    return () => controller.detach();
  }, [controller]);

  const items = useMemo<PlayableItem[]>(
    () =>
      segments.flatMap((segment) => {
        const url = api.audioUrl(segment.audio_url); // null for text-only parts and for anything not ours
        return url === null ? [] : [{ index: segment.index, url }];
      }),
    [api, segments],
  );

  useEffect(() => {
    controller.setPlaylist(items, complete);
  }, [controller, items, complete]);

  const state = useSyncExternalStore(controller.subscribe, controller.getState);
  return { state, controller };
}
