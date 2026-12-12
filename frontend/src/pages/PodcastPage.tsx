import { useEffect, useId, useRef, useState } from "react";
import { type ApiClient } from "../api/client";
import type { HostRole, Podcast, VoiceList } from "../api/types";
import { isBusy, usePodcast } from "../podcast/usePodcast";
import { ROLE_LABEL, rolesOf, turnAt, turnStarts, voicedCount } from "../podcast/roles";
import { formatTime } from "../player/PlayerBar";
import { VoiceSelect, podcastMessage } from "./PodcastStudioPage";

export interface PodcastPageProps {
  api: ApiClient;
  podcastId: string;
  /** Called after the podcast was deleted. */
  onGone: () => void;
  /** How often to ask the server while it is working (tests use a short time). */
  pollMs?: number;
}

interface Draft {
  title: string;
  texts: string[];
}

const draftOf = (p: Podcast): Draft => ({ title: p.title, texts: p.turns.map((t) => t.text) });
const sameDraft = (d: Draft, p: Podcast): boolean =>
  d.title === p.title && d.texts.length === p.turns.length && d.texts.every((t, i) => t === p.turns[i]?.text);

/** One podcast: its script (editable), the hosts' voices, and the finished episode. */
export function PodcastPage({ api, podcastId, onGone, pollMs }: PodcastPageProps) {
  const state = usePodcast(api, podcastId, pollMs);
  const { podcast } = state;
  const [voices, setVoices] = useState<VoiceList | null>(null);
  const [draft, setDraft] = useState<Draft | null>(null);
  const [problem, setProblem] = useState<string | null>(null); // the last action that failed
  const [saving, setSaving] = useState(false);
  const [current, setCurrent] = useState(-1);
  const audioRef = useRef<HTMLAudioElement | null>(null);
  const titleId = useId();

  useEffect(() => {
    const abort = new AbortController();
    api.getVoices(abort.signal).then(setVoices).catch(() => undefined);
    return () => abort.abort();
  }, [api]);

  // The editable copy starts from the saved script once, and never gets overwritten while the person types.
  useEffect(() => {
    if (podcast !== null && podcast.status === "ready" && draft === null) setDraft(draftOf(podcast));
  }, [podcast, draft]);

  if (state.notFound) {
    return (
      <section className="card">
        <h1>Podcast not found</h1>
        <p>This podcast does not exist (it may have been deleted).</p>
        <a href="#/podcast">Start a new podcast</a>
      </section>
    );
  }
  if (podcast === null) {
    return (
      <section className="card" aria-busy={state.loadError === null}>
        {state.loadError !== null ? (
          <p role="alert" className="error">
            {state.loadError}
          </p>
        ) : (
          <p role="status">Loading the podcast…</p>
        )}
      </section>
    );
  }

  const busy = isBusy(podcast);
  const rendering = podcast.audio.status === "rendering";
  const dirty = draft !== null && !sameDraft(draft, podcast);
  const choices = voices?.voices.filter((v) => v.language === podcast.language) ?? [];
  const episodeUrl = api.audioUrl(podcast.audio.url);
  const starts = turnStarts(podcast.turns);

  async function act(work: () => Promise<void>) {
    setProblem(null);
    try {
      await work();
    } catch (e) {
      setProblem(podcastMessage(e));
    }
  }

  const saveScript = () =>
    act(async () => {
      if (draft === null) return;
      setSaving(true);
      try {
        const saved = await api.savePodcastScript(podcastId, {
          title: draft.title.trim(),
          language: podcast.language,
          turns: podcast.turns.map((t, i) => ({ speaker: t.speaker, text: (draft.texts[i] ?? "").trim() })),
        });
        state.accept(saved);
        setDraft(draftOf(saved));
        setCurrent(-1);
      } finally {
        setSaving(false);
      }
    });

  const changeVoice = (role: HostRole, id: string) =>
    act(async () => {
      if (id === "") return; // "Default voice" is only for starting a podcast
      await api.setPodcastVoices(podcastId, { [role]: id });
      state.refresh();
    });

  const playFrom = (index: number) => {
    const audio = audioRef.current;
    const start = starts[index];
    if (audio === null || start === undefined) return;
    audio.currentTime = start;
    void audio.play().catch(() => undefined);
  };

  return (
    <div className="podcast">
      <section className="card" aria-labelledby={titleId}>
        <h1 id={titleId}>{podcast.title !== "" ? podcast.title : "Your podcast"}</h1>
        <p className="muted">
          {podcast.hosts} hosts · about {podcast.minutes} minute{podcast.minutes === 1 ? "" : "s"}
          {podcast.word_count > 0 ? ` · ${podcast.word_count.toLocaleString("en-US")} words` : ""}
        </p>

        {podcast.status === "generating" && (
          <>
            <p role="status">Writing the script… this usually takes under a minute.</p>
            <button type="button" className="secondary" onClick={() => void act(() => api.cancelPodcast(podcastId).then(state.refresh))}>
              Cancel
            </button>
          </>
        )}
        {podcast.status === "failed" && (
          <p role="alert" className="error">
            The script could not be written{podcast.error !== null ? `: ${podcast.error.message}` : "."} Your notes were not saved; go back and try again.
          </p>
        )}
        {podcast.status === "cancelled" && <p role="status">This podcast was cancelled.</p>}
        {(podcast.status === "failed" || podcast.status === "cancelled") && <a href="#/podcast">Start a new podcast</a>}
      </section>

      {podcast.status === "ready" && (
        <>
          <section className="card" aria-labelledby="audio-heading">
            <h2 id="audio-heading">Episode</h2>
            {rendering && (
              <>
                <p role="status">
                  Voicing the episode: {voicedCount(podcast)} of {podcast.turns.length} parts done…
                </p>
                <progress max={podcast.turns.length} value={voicedCount(podcast)} aria-label="Voicing progress" />
                <button type="button" className="secondary" onClick={() => void act(() => api.cancelPodcastRender(podcastId).then(state.refresh))}>
                  Cancel voicing
                </button>
              </>
            )}
            {podcast.audio.status === "done" && episodeUrl !== null && (
              <>
                <audio
                  ref={audioRef}
                  controls
                  src={episodeUrl}
                  aria-label="Podcast episode"
                  onTimeUpdate={(e) => setCurrent(turnAt(podcast, e.currentTarget.currentTime))}
                />
                <p className="muted">
                  Length {formatTime((podcast.audio.duration_ms ?? 0) / 1000)} ·{" "}
                  <a href={episodeUrl} download={`${slug(podcast.title)}.wav`}>
                    Download the episode (WAV)
                  </a>
                </p>
              </>
            )}
            {!rendering && podcast.audio.status !== "done" && (
              <>
                {podcast.audio.status === "failed" && (
                  <p role="alert" className="error">
                    Voicing failed{podcast.audio.error !== null ? `: ${podcast.audio.error.message}` : "."} You can try again.
                  </p>
                )}
                {podcast.audio.status === "cancelled" && <p role="status">Voicing was cancelled.</p>}
                {podcast.turns.some((t) => t.audio_url !== null) && (
                  <p className="muted">Only the parts you changed will be voiced again.</p>
                )}
                <button
                  type="button"
                  className="primary"
                  disabled={busy || dirty || saving}
                  onClick={() => void act(() => api.renderPodcast(podcastId).then(state.refresh))}
                >
                  Voice the episode
                </button>
                {dirty && <p className="muted">Save your changes to the script first.</p>}
              </>
            )}
          </section>

          {choices.length > 0 && (
            <section className="card" aria-labelledby="voices-heading">
              <h2 id="voices-heading">Voices</h2>
              {rolesOf(podcast.hosts).map((role) => (
                <VoiceSelect
                  key={role}
                  role={role}
                  value={podcast.voices[role] ?? ""}
                  voices={choices}
                  disabled={busy}
                  onChange={(id) => void changeVoice(role, id)}
                />
              ))}
              <p className="muted">Changing a voice means the whole episode is voiced again. Each host needs a different voice.</p>
            </section>
          )}

          <section className="card" aria-labelledby="script-heading">
            <h2 id="script-heading">Script</h2>
            <p className="muted">Edit anything the hosts say, then save. Keep it to plain spoken sentences (no links, formulas or notes in brackets).</p>
            <form
              onSubmit={(e) => {
                e.preventDefault();
                void saveScript();
              }}
            >
              <label htmlFor="podcast-title">Title</label>
              <input
                id="podcast-title"
                type="text"
                value={draft?.title ?? podcast.title}
                maxLength={120}
                onChange={(e) => setDraft((d) => (d === null ? d : { ...d, title: e.target.value }))}
                disabled={busy}
              />
              <ol className="podcast-turns">
                {podcast.turns.map((turn, i) => (
                  <li key={turn.index} aria-current={current === i ? "true" : undefined} className={current === i ? "podcast-turn podcast-turn-current" : "podcast-turn"}>
                    <label htmlFor={`turn-${i}`}>
                      {ROLE_LABEL[turn.speaker]}, part {i + 1}
                    </label>
                    <textarea
                      id={`turn-${i}`}
                      rows={3}
                      value={draft?.texts[i] ?? turn.text}
                      onChange={(e) =>
                        setDraft((d) => (d === null ? d : { ...d, texts: d.texts.map((t, k) => (k === i ? e.target.value : t)) }))
                      }
                      disabled={busy}
                    />
                    {podcast.audio.status === "done" && !dirty && (
                      <button type="button" className="link-button" onClick={() => playFrom(i)}>
                        Play from {ROLE_LABEL[turn.speaker]}, part {i + 1}
                      </button>
                    )}
                  </li>
                ))}
              </ol>
              <div className="row actions">
                <button type="submit" className="primary" disabled={!dirty || busy || saving}>
                  {saving ? "Saving…" : "Save script"}
                </button>
                {dirty && (
                  <button type="button" className="secondary" onClick={() => setDraft(draftOf(podcast))} disabled={saving}>
                    Discard changes
                  </button>
                )}
              </div>
            </form>
          </section>
        </>
      )}

      {problem !== null && (
        <p role="alert" className="error">
          {problem}
        </p>
      )}

      {podcast.status !== "generating" && (
        <p>
          <a href="#/podcast">New podcast</a>
          {" · "}
          <button
            type="button"
            className="link-button"
            disabled={busy}
            onClick={() => void act(() => api.deletePodcast(podcastId).then(onGone))}
          >
            Delete this podcast
          </button>
        </p>
      )}
    </div>
  );
}

function slug(title: string): string {
  const s = title
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
  return s !== "" ? s.slice(0, 60) : "podcast";
}
