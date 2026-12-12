import { useEffect, useId, useState, type FormEvent } from "react";
import { ApiError, type ApiClient } from "../api/client";
import {
  MAX_PODCAST_MINUTES,
  MIN_PODCAST_MINUTES,
  type CreatePodcastRequest,
  type HostRole,
  type PodcastSummary,
  type PodcastVoices,
  type VoiceList,
} from "../api/types";
import { podcastHash } from "../router";
import { ROLE_LABEL, rolesOf } from "../podcast/roles";
import { MAX_NOTES_CHARACTERS, countCharacters } from "./InputPage";

const LANGUAGES: ReadonlyArray<{ value: "en" | "hi"; label: string }> = [
  { value: "en", label: "English" },
  { value: "hi", label: "Hindi (हिन्दी)" },
];

export function podcastMessage(error: unknown): string {
  if (error instanceof ApiError) {
    if (error.code === "network") return "Cannot reach the PodClass server. Is it running?";
    if (error.code === "rate_limited") return "The server is busy. Please wait a few seconds and try again.";
    if (error.code === "voice_unavailable") return "This server has no voice installed for this language, so it cannot make audio yet.";
    return error.message;
  }
  return "Something went wrong. Please try again.";
}

export interface PodcastStudioPageProps {
  api: ApiClient;
  onCreated: (id: string) => void;
}

/** Start a new podcast from notes, and see the ones made before. */
export function PodcastStudioPage({ api, onCreated }: PodcastStudioPageProps) {
  const [notes, setNotes] = useState("");
  const [language, setLanguage] = useState<"en" | "hi">("en");
  const [hosts, setHosts] = useState<2 | 3>(3);
  const [minutes, setMinutes] = useState(5);
  const [chosen, setChosen] = useState<PodcastVoices>({});
  const [voices, setVoices] = useState<VoiceList | null>(null);
  const [recent, setRecent] = useState<PodcastSummary[]>([]);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const ids = { notes: useId(), language: useId(), minutes: useId(), count: useId() };

  useEffect(() => {
    const abort = new AbortController();
    api.getVoices(abort.signal).then(setVoices).catch(() => undefined);
    api.listPodcasts(8, 0, abort.signal).then(setRecent).catch(() => undefined);
    return () => abort.abort();
  }, [api]);

  const characters = countCharacters(notes);
  const tooLong = characters > MAX_NOTES_CHARACTERS;
  const minutesOk = Number.isInteger(minutes) && minutes >= MIN_PODCAST_MINUTES && minutes <= MAX_PODCAST_MINUTES;
  const canSubmit = characters > 0 && !tooLong && minutesOk && !busy;
  const choices = voices?.voices.filter((v) => v.language === language) ?? [];

  async function submit(event: FormEvent) {
    event.preventDefault();
    if (!canSubmit) return;
    setBusy(true);
    setError(null);
    const picked: PodcastVoices = {};
    for (const role of rolesOf(hosts)) {
      const id = chosen[role];
      if (id !== undefined && id !== "") picked[role] = id;
    }
    const request: CreatePodcastRequest = {
      notes: notes.trim(),
      language,
      hosts,
      minutes,
      ...(Object.keys(picked).length > 0 ? { voices: picked } : {}),
    };
    try {
      const created = await api.createPodcast(request);
      onCreated(created.id);
    } catch (e) {
      setError(podcastMessage(e));
      setBusy(false);
    }
  }

  return (
    <>
      <form className="card input-form" onSubmit={(e) => void submit(e)} aria-busy={busy}>
        <h1>Turn your notes into a podcast</h1>
        <p className="muted">
          Two or three hosts talk through your notes like a real show. You can edit what they say before it is voiced.
        </p>

        <label htmlFor={ids.notes}>Notes for the podcast</label>
        <textarea
          id={ids.notes}
          value={notes}
          onChange={(e) => setNotes(e.target.value)}
          rows={10}
          placeholder="Paste the text the hosts should talk about..."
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
            <select
              id={ids.language}
              value={language}
              onChange={(e) => {
                setLanguage(e.target.value as "en" | "hi");
                setChosen({}); // voices belong to a language
              }}
              disabled={busy}
            >
              {LANGUAGES.map((l) => (
                <option key={l.value} value={l.value}>
                  {l.label}
                </option>
              ))}
            </select>
          </div>
          <div>
            <label htmlFor={ids.minutes}>Length in minutes</label>
            <input
              id={ids.minutes}
              type="number"
              min={MIN_PODCAST_MINUTES}
              max={MAX_PODCAST_MINUTES}
              value={Number.isNaN(minutes) ? "" : minutes}
              onChange={(e) => setMinutes(e.target.value === "" ? Number.NaN : Number(e.target.value))}
              aria-invalid={!minutesOk}
              disabled={busy}
            />
          </div>
        </div>
        {!minutesOk && (
          <p className="error">
            Choose a whole number of minutes from {MIN_PODCAST_MINUTES} to {MAX_PODCAST_MINUTES}.
          </p>
        )}

        <fieldset className="hosts">
          <legend>Hosts</legend>
          <label className="choice">
            <input type="radio" name="hosts" checked={hosts === 3} onChange={() => setHosts(3)} disabled={busy} />
            Three: presenter, expert and a curious student
          </label>
          <label className="choice">
            <input type="radio" name="hosts" checked={hosts === 2} onChange={() => setHosts(2)} disabled={busy} />
            Two: presenter and expert
          </label>
        </fieldset>

        {choices.length > 0 && (
          <details className="voice-picker">
            <summary>Choose the voices (optional)</summary>
            {rolesOf(hosts).map((role) => (
              <VoiceSelect
                key={role}
                role={role}
                value={chosen[role] ?? ""}
                voices={choices}
                disabled={busy}
                onChange={(id) => setChosen((c) => ({ ...c, [role]: id }))}
              />
            ))}
            <p className="muted">Each host needs a different voice. Leave a choice on "Default voice" to let PodClass pick.</p>
          </details>
        )}

        {error !== null && (
          <p role="alert" className="error">
            {error}
          </p>
        )}
        <button type="submit" className="primary" disabled={!canSubmit}>
          {busy ? "Starting…" : "Write the podcast"}
        </button>
      </form>

      {recent.length > 0 && (
        <section className="card" aria-labelledby="recent-podcasts">
          <h2 id="recent-podcasts">Your podcasts</h2>
          <ul className="recent-list">
            {recent.map((p) => (
              <li key={p.id}>
                <a href={podcastHash(p.id)}>{p.title !== "" ? p.title : "Untitled podcast"}</a>
                <span className="muted">
                  {" "}
                  · {p.hosts} hosts · about {p.minutes} min{p.status === "generating" ? " · writing…" : p.status === "failed" ? " · failed" : ""}
                </span>
              </li>
            ))}
          </ul>
        </section>
      )}
    </>
  );
}

export interface VoiceSelectProps {
  role: HostRole;
  value: string;
  voices: VoiceList["voices"];
  disabled?: boolean;
  onChange: (id: string) => void;
}

/** One host's voice. "" = the default voice for that role. */
export function VoiceSelect({ role, value, voices, disabled, onChange }: VoiceSelectProps) {
  const id = useId();
  return (
    <div className="voice-select">
      <label htmlFor={id}>{ROLE_LABEL[role]}'s voice</label>
      <select id={id} value={value} onChange={(e) => onChange(e.target.value)} disabled={disabled}>
        <option value="">Default voice</option>
        {voices.map((v) => (
          <option key={v.id} value={v.id} disabled={!v.available}>
            {v.name} — {v.description}
            {v.available ? "" : " (not available on this server)"}
          </option>
        ))}
      </select>
    </div>
  );
}
