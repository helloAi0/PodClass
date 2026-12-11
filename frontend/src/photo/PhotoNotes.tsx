import { useEffect, useId, useRef, useState, type ChangeEvent } from "react";
import { ApiError, type ApiClient } from "../api/client";
import { MAX_PHOTO_BYTES, type ImageInfo, type Language, type OcrResult } from "../api/types";
import { PhotoReview } from "./PhotoReview";

type Stage =
  | { name: "idle" }
  | { name: "uploading" }
  | { name: "reading"; image: ImageInfo }
  | { name: "review"; image: ImageInfo; result: OcrResult };

function photoProblem(file: File): string | null {
  if (file.type !== "image/jpeg" && file.type !== "image/png") {
    return "Please choose a JPEG or PNG photo. (iPhone photos in HEIC format: set the camera to Most Compatible, or take a screenshot.)";
  }
  if (file.size === 0) return "That file is empty.";
  if (file.size > MAX_PHOTO_BYTES) return "That photo is larger than 8 MB. Please choose a smaller one.";
  return null;
}

function messageFor(error: unknown): string {
  if (error instanceof ApiError) {
    if (error.code === "network") return "Cannot reach the PodClass server. Is it running?";
    if (error.status === 503) return "This server cannot read photos yet: it needs a Gemini key to be set up on the server (see the setup guide).";
    if (error.status === 429) return "The server is busy. Please wait a few seconds and try again.";
    return error.message;
  }
  return "Something went wrong with the photo. Please try again.";
}

export interface PhotoNotesProps {
  api: ApiClient;
  language: Language;
  /** The confirmed text, ready to put in the notes box. */
  onText: (text: string) => void;
  disabled?: boolean;
}

/** Photo of notes -> upload -> read -> student review -> text. The photo is deleted once it is used or discarded. */
export function PhotoNotes({ api, language, onText, disabled = false }: PhotoNotesProps) {
  const [stage, setStage] = useState<Stage>({ name: "idle" });
  const [error, setError] = useState<string | null>(null);
  const abort = useRef<AbortController | null>(null);
  const input = useRef<HTMLInputElement>(null);
  const photoId = useRef<string | null>(null); // for cleanup when the page is left
  const inputId = useId();

  useEffect(
    () => () => {
      abort.current?.abort();
      if (photoId.current !== null) void api.deleteImage(photoId.current).catch(() => undefined);
    },
    [api],
  );

  function discard() {
    abort.current?.abort();
    if (photoId.current !== null) void api.deleteImage(photoId.current).catch(() => undefined);
    photoId.current = null;
    setStage({ name: "idle" });
    if (input.current) input.current.value = "";
  }

  async function chosen(event: ChangeEvent<HTMLInputElement>) {
    const file = event.target.files?.[0];
    if (!file) return;
    setError(null);
    const problem = photoProblem(file);
    if (problem !== null) {
      setError(problem);
      event.target.value = "";
      return;
    }
    abort.current?.abort();
    const controller = new AbortController();
    abort.current = controller;
    try {
      setStage({ name: "uploading" });
      const image = await api.uploadImage(file, controller.signal);
      photoId.current = image.id;
      setStage({ name: "reading", image });
      const result = await api.readImage(image.id, { language, orientation: image.exif_orientation }, controller.signal);
      setStage({ name: "review", image, result });
    } catch (e) {
      if (e instanceof DOMException && e.name === "AbortError") return;
      setError(messageFor(e));
      if (photoId.current !== null) void api.deleteImage(photoId.current).catch(() => undefined);
      photoId.current = null;
      setStage({ name: "idle" });
    } finally {
      if (input.current) input.current.value = "";
    }
  }

  function use(text: string) {
    if (photoId.current !== null) void api.deleteImage(photoId.current).catch(() => undefined);
    photoId.current = null;
    setStage({ name: "idle" });
    onText(text);
  }

  const working = stage.name === "uploading" || stage.name === "reading";

  return (
    <div className="photo-notes">
      {stage.name === "review" ? (
        <PhotoReview photoUrl={api.imageUrl(stage.image.id)} blocks={stage.result.blocks} onUse={use} onCancel={discard} />
      ) : (
        <>
          <label htmlFor={inputId}>Or add a photo of a page</label>
          <input
            ref={input}
            id={inputId}
            type="file"
            accept="image/jpeg,image/png"
            capture="environment"
            onChange={(e) => void chosen(e)}
            disabled={disabled || working}
          />
          <p className="muted">
            A photo is sent to the server (and, with a Gemini key, to Google) to read the text. Location and camera data are removed, and the photo is deleted
            when you are done.
          </p>
          {working && (
            <p role="status" aria-live="polite">
              {stage.name === "uploading" ? "Uploading your photo…" : "Reading the text…"}{" "}
              <button type="button" className="link-button" onClick={discard}>
                Cancel
              </button>
            </p>
          )}
        </>
      )}
      {error !== null && (
        <p role="alert" className="error">
          {error}
        </p>
      )}
    </div>
  );
}
