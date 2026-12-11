import { useEffect, useMemo, useRef, useState } from "react";
import type { Language } from "../api/types";
import { SpeakButton } from "../voice/SpeakButton";
import type { RecorderDeps } from "../voice/useRecorder";
import type { ApiClient } from "../api/client";
import { MAX_QUESTION_BYTES, type AnswerStyle, type Segment, type TutorAnswer, type TutorSnapshot } from "../api/types";
import type { AudioFactory } from "../player/usePlayer";
import { usePlayer } from "../player/usePlayer";
import { formatTime } from "../player/PlayerBar";
import { RichText } from "../rich/RichText";
import type { UseTutor } from "./useTutor";

const QUICK_ACTIONS: ReadonlyArray<{ style: Exclude<AnswerStyle, "free">; label: string }> = [
  { style: "simpler", label: "Explain it simpler" },
  { style: "deeper", label: "Go deeper" },
  { style: "example", label: "Give an example" },
  { style: "quiz", label: "Quiz me" },
];

const utf8Bytes = (text: string): number => new TextEncoder().encode(text).length;

/** An answer's audio: one small player of its own, so the lesson's player is never disturbed. */
function AnswerAudio({
  api,
  answer,
  autoPlay,
  silence,
  createAudio,
}: {
  api: ApiClient;
  answer: TutorAnswer;
  /** Start by itself once (this is the answer the student is waiting for). */
  autoPlay: boolean;
  /** The lesson is playing again: stop the answer. */
  silence: boolean;
  createAudio?: AudioFactory;
}) {
  const asSegment = useMemo<Segment[]>(
    () => [
      { index: answer.id, kind: "answer", display_text: "", spoken_text: answer.spoken_text, audio_url: answer.audio_url, duration_ms: answer.duration_ms },
    ],
    [answer.id, answer.spoken_text, answer.audio_url, answer.duration_ms],
  );
  const { state, controller } = usePlayer(api, asSegment, true, createAudio);
  const started = useRef(false);
  useEffect(() => {
    if (autoPlay && !started.current && state.available > 0) {
      started.current = true;
      controller.start(); // the browser may refuse without a recent click: the button below then works
    }
  }, [autoPlay, controller, state.available]);
  useEffect(() => {
    if (silence) controller.pause();
  }, [silence, controller]);
  if (state.available === 0) return null;
  const playing = state.status === "playing" || state.status === "loading";
  return (
    <div className="answer-audio">
      <button onClick={() => controller.toggle()} aria-label={playing ? "Pause the answer" : "Play the answer aloud"}>
        {playing ? "⏸ Pause answer" : state.status === "finished" ? "▶ Play answer again" : "▶ Play answer"}
      </button>
      <span className="time">
        {formatTime(state.position)} / {formatTime(state.duration > 0 ? state.duration : answer.duration_ms / 1000)}
      </span>
    </div>
  );
}

function AnswerCard({
  api,
  answer,
  latest,
  waitingForIt,
  silence,
  createAudio,
}: {
  api: ApiClient;
  answer: TutorAnswer;
  latest: boolean;
  waitingForIt: boolean;
  silence: boolean;
  createAudio?: AudioFactory;
}) {
  return (
    <article className="card answer" aria-label={`Question: ${answer.question}`}>
      <p className="question">
        <strong>You asked:</strong> {answer.question}
      </p>
      {answer.status === "pending" && (
        <p className="muted" aria-live="polite">
          Thinking…
        </p>
      )}
      {answer.status === "ready" && (
        <>
          <RichText text={answer.display_text} />
          <AnswerAudio api={api} answer={answer} autoPlay={latest && waitingForIt} silence={silence} {...(createAudio ? { createAudio } : {})} />
          <details>
            <summary>What is said aloud</summary>
            <p className="narration">{answer.spoken_text}</p>
          </details>
        </>
      )}
      {answer.status === "failed" && <p className="error">The tutor could not answer this one. Please try asking again.</p>}
      {answer.status === "cancelled" && <p className="muted">Cancelled.</p>}
    </article>
  );
}

export interface TutorPanelProps {
  api: ApiClient;
  snapshot: TutorSnapshot;
  tutor: UseTutor;
  /** "Part 2 of 5" style text for where the student stopped. */
  aboutLabel: string | null;
  /** The lesson itself is playing right now (answers must be silent). */
  lessonPlaying: boolean;
  /** Called when the student presses Resume; the page restarts the lesson at the stored place. */
  onResume: () => void;
  /** Called to cancel a running answer (the same as interrupting again). */
  onCancelAnswer: () => void;
  createAudio?: AudioFactory;
  /** The lesson's language, so speech is read in it. */
  language?: Language;
  /** Tests give a scripted microphone. */
  recorder?: RecorderDeps;
}

/** Everything the student sees about the tutor: the question box, quick actions, answers, Resume. */
export function TutorPanel({ api, snapshot, tutor, aboutLabel, lessonPlaying, onResume, onCancelAnswer, createAudio, language = "en", recorder }: TutorPanelProps) {
  const [question, setQuestion] = useState("");
  const [askAfterLesson, setAskAfterLesson] = useState(false);
  const textarea = useRef<HTMLTextAreaElement | null>(null);
  const region = useRef<HTMLElement | null>(null);

  const interrupted = snapshot.state === "interrupted";
  const answering = snapshot.state === "answering";
  const answerPlaying = snapshot.state === "answer_playing";
  const completed = snapshot.state === "completed";
  const open = interrupted || answering || answerPlaying || (completed && askAfterLesson);
  const hasAnswers = snapshot.answers.length > 0;

  // When the panel opens by an interrupt: bring it into view and put the cursor in the question box.
  const wasOpen = useRef(false);
  useEffect(() => {
    if (open && !wasOpen.current) {
      region.current?.scrollIntoView?.({ block: "nearest" });
      textarea.current?.focus({ preventScroll: true });
    }
    wasOpen.current = open;
  }, [open]);

  useEffect(() => {
    if (!completed) setAskAfterLesson(false);
  }, [completed]);

  if (!open && !hasAnswers && !completed) return null;

  const bytes = utf8Bytes(question);
  const tooLong = bytes > MAX_QUESTION_BYTES;
  const canAsk = (interrupted || completed) && !tutor.busy;
  const send = (style: AnswerStyle) => {
    void tutor.ask(question, style).then((reply) => {
      if (reply !== null) setQuestion("");
    });
  };
  const latestId = snapshot.answers.length > 0 ? snapshot.answers[snapshot.answers.length - 1]!.id : null;

  return (
    <section className="card tutor" role="region" aria-label="Ask the tutor" ref={region}>
      {completed && !askAfterLesson && (
        <>
          <h2>Questions</h2>
          <button className="primary" onClick={() => setAskAfterLesson(true)}>
            Ask a question about this lesson
          </button>
        </>
      )}
      {open && (
        <>
          <h2>{completed ? "Ask about the lesson" : "Ask the tutor"}</h2>
          {aboutLabel !== null && !completed && <p className="muted">The lesson is paused at {aboutLabel}.</p>}
          {(interrupted || completed) && (
            <>
              <label htmlFor="tutor-question">Your question</label>
              <textarea
                id="tutor-question"
                ref={textarea}
                rows={3}
                value={question}
                onChange={(e) => setQuestion(e.target.value)}
                aria-describedby="tutor-question-hint"
                aria-invalid={tooLong}
                placeholder="What would you like to understand better?"
              />
              <p id="tutor-question-hint" className={tooLong ? "error" : "muted"}>
                {tooLong
                  ? `Too long: ${bytes} of ${MAX_QUESTION_BYTES} bytes. Please shorten it (a Hindi letter counts as 3).`
                  : `${bytes} of ${MAX_QUESTION_BYTES} bytes`}
              </p>
              <div className="row actions">
                <button className="primary" disabled={!canAsk || tooLong || question.trim() === ""} onClick={() => send("free")}>
                  Ask
                </button>
              </div>
              <SpeakButton
                api={api}
                language={language}
                disabled={!canAsk}
                {...(recorder ? { recorder } : {})}
                onText={(text) => {
                  setQuestion((current) => (current.trim() === "" ? text : `${current.trimEnd()} ${text}`));
                  textarea.current?.focus({ preventScroll: true });
                }}
              />
              <div className="row quick" role="group" aria-label="Quick questions">
                {QUICK_ACTIONS.map((q) => (
                  <button key={q.style} disabled={!canAsk || tooLong} onClick={() => send(q.style)}>
                    {q.label}
                  </button>
                ))}
              </div>
            </>
          )}
          {answering && (
            <div className="row">
              <p className="status" role="status" aria-label="Tutor status" aria-live="polite">
                Thinking about your question…
              </p>
              <button onClick={onCancelAnswer} disabled={tutor.busy}>
                Cancel
              </button>
            </div>
          )}
          {tutor.error !== null && (
            <p role="alert" className="error">
              {tutor.error}
            </p>
          )}
          <div className="row">
            <button
              className={answerPlaying || interrupted ? "primary" : ""}
              onClick={completed ? () => setAskAfterLesson(false) : onResume}
              disabled={tutor.busy || answering}
            >
              {completed ? "Close" : snapshot.resume_point === null ? "Done" : "Resume the lesson"}
            </button>
          </div>
        </>
      )}
      {hasAnswers && (
        <div className="answers">
          {snapshot.answers.map((answer) => (
            <AnswerCard
              key={answer.id}
              api={api}
              answer={answer}
              latest={answer.id === latestId}
              waitingForIt={answerPlaying}
              silence={lessonPlaying}
              {...(createAudio ? { createAudio } : {})}
            />
          ))}
        </div>
      )}
    </section>
  );
}
