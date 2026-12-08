import { useId, useState, type FormEvent } from "react";
import { ApiError, type ApiClient } from "../api/client";
import type { Language, Level } from "../api/types";
import type { LessonStore } from "../storage/store";
import { RecentLessons } from "./RecentLessons";

/** Mirrors the backend limit (API_SPECIFICATION.md): counted in Unicode characters, not UTF-16 units. */
export const MAX_NOTES_CHARACTERS = 20_000;

export const countCharacters = (text: string): number => [...text.trim()].length;

const LANGUAGES: ReadonlyArray<{ value: Language; label: string }> = [
  { value: "en", label: "English" },
  { value: "hi", label: "Hindi (text only for now)" },
  { value: "hinglish", label: "Hinglish (text only for now)" },
];

const LEVELS: ReadonlyArray<{ value: Level; label: string }> = [
  { value: "school", label: "School" },
  { value: "undergraduate", label: "Undergraduate" },
  { value: "postgraduate", label: "Postgraduate" },
];

function messageFor(error: unknown): string {
  if (error instanceof ApiError) {
    if (error.code === "network") return "Cannot reach the PodClass server. Is it running?";
    if (error.code === "rate_limited") return "The server is busy. Please wait a few seconds and try again.";
    return error.message;
  }
  return "Something went wrong. Please try again.";
}

export interface InputPageProps {
  api: ApiClient;
  onCreated: (lessonId: string) => void;
  store: LessonStore;
}

export function InputPage({ api, onCreated, store }: InputPageProps) {
  const [notes, setNotes] = useState("");
  const [language, setLanguage] = useState<Language>("en");
  const [level, setLevel] = useState<Level>("undergraduate");
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const ids = { notes: useId(), language: useId(), level: useId(), count: useId() };

  const characters = countCharacters(notes);
  const tooLong = characters > MAX_NOTES_CHARACTERS;
  const canSubmit = characters > 0 && !tooLong && !busy;

  async function submit(event: FormEvent) {
    event.preventDefault();
    if (!canSubmit) return;
    setBusy(true);
    setError(null);
    try {
      const created = await api.createLesson({ notes: notes.trim(), language, level });
      onCreated(created.id);
    } catch (e) {
      setError(messageFor(e));
      setBusy(false);
    }
  }

  return (
    <>
    <form className="card input-form" onSubmit={(e) => void submit(e)} aria-busy={busy}>
      <h1>Turn your notes into a lesson</h1>
      <p className="muted">Paste text from your notes or textbook. PodClass explains it step by step and reads it aloud.</p>

      <label htmlFor={ids.notes}>Your notes</label>
      <textarea
        id={ids.notes}
        value={notes}
        onChange={(e) => setNotes(e.target.value)}
        rows={10}
        placeholder="For example: Ohm's law says V = I R ..."
        aria-describedby={ids.count}
        aria-invalid={tooLong}
        disabled={busy}
      />
      <p id={ids.count} className={tooLong ? "error" : "muted"}>
        {characters.toLocaleString("en-US")} / {MAX_NOTES_CHARACTERS.toLocaleString("en-US")} characters
        {tooLong ? " — too long; please shorten it" : ""}
      </p>

      <div className="row">
        <div>
          <label htmlFor={ids.language}>Language</label>
          <select id={ids.language} value={language} onChange={(e) => setLanguage(e.target.value as Language)} disabled={busy}>
            {LANGUAGES.map((l) => (
              <option key={l.value} value={l.value}>
                {l.label}
              </option>
            ))}
          </select>
        </div>
        <div>
          <label htmlFor={ids.level}>Level</label>
          <select id={ids.level} value={level} onChange={(e) => setLevel(e.target.value as Level)} disabled={busy}>
            {LEVELS.map((l) => (
              <option key={l.value} value={l.value}>
                {l.label}
              </option>
            ))}
          </select>
        </div>
      </div>

      {error !== null && (
        <p role="alert" className="error">
          {error}
        </p>
      )}

      <button type="submit" className="primary" disabled={!canSubmit}>
        {busy ? "Starting…" : "Create lesson"}
      </button>
    </form>
    <RecentLessons store={store} />
    </>
  );
}
