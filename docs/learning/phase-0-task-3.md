# Phase 0, Task 3 — Project Plan (PROJECT_PLAN.md)

Study notes in the 13-step teaching format.

---

## 1. The concept — "Why write a plan with acceptance criteria?"

A roadmap that only lists features ("add podcasts") can't tell you when you're finished. **Acceptance criteria** turn each phase into checks you can pass or fail: "Audio stops within 200 ms of pressing Interrupt." That makes progress honest, and it gives you concrete numbers to talk about in interviews.

## 2. The structure

Every phase has four parts: **Goal → Deliverables → Acceptance criteria → Risks.** A global **Definition of Done** applies to every task: it builds, it's tested, there are no secrets, notes are written, and every claim has a source.

## 3. The workflow it defines

- One branch and pull request per phase: `phase-N/<topic>`
- Conventional Commits: `docs(phase-0): …`, `feat(backend): …`
- A release tag `v0.N.0` at the end of each phase from Phase 2, ending at `v1.0.0` after Phase 11
- Every task produces code/docs, a study note, and a status update

## 4. Key decisions

| Decision | Why |
| :--- | :--- |
| **MVP line after Phase 5** | Paste → interruptible spoken lesson in a browser is already a complete, demo-able product. Phases 6–11 add breadth. Reduces the risk of never finishing (R8). |
| **Console prototype (Phase 2) before HTTP (Phase 3)** | Prove the hardest part (LLM → valid JSON → audio) with the fewest moving parts. |
| **Targets marked as targets** | Numbers like "≤ 8 s to first audio" are goals until measured; the plan says where each is first measured. |
| **Risk register with mitigations** | Shows you planned for vendor limits, bad JSON, licences, and prompt injection up front. |

## 5–6. Files created

```text
PodClass/
├── PROJECT_PLAN.md                    # roadmap, criteria, metrics, risks
└── docs/learning/phase-0-task-3.md    # these notes
```

## 7. The important parts explained

- **Phase 0 task breakdown (Tasks 4–11):** LLM, TTS, STT and OCR comparisons → C++ library selection → security → licences → review. Each fills a row of ARCHITECTURE.md §12.
- **Testable criteria examples:**
  - Phase 2: "LaTeX never appears in `spoken_text`." A test checks for `\`, `$`, `^` and `_`.
  - Phase 3: "Cancel stops the job." Verified with a mock provider that counts calls.
  - Phase 4: "No API keys in the JS bundle." CI greps `dist/`.
  - Phase 7: "A `.exe` renamed to `.jpg` is rejected." Proves the server checks the file's real content (magic bytes), not just its extension.
- **Target metrics table:** time to first audio, interrupt latency, long-form gap, test coverage, zero client secrets.

## 8–9. Running it

Open `PROJECT_PLAN.md` on GitHub. The roadmap diagram renders, and the checkboxes show what is still open.

## 10. Common problems

- **Vague criteria** ("works well") can't be tested. Rewrite as observable behaviour with a number or a yes/no check.
- **Plans that drift from reality.** Update the Phase 0 task table and `PROJECT_STATUS.md` after every task.

## 11. Testing

The roadmap Mermaid diagram was rendered with `mmdc` and passed.

## 12. What comes next

**Phase 0, Task 4:** compare LLM providers (cloud free tiers plus an optional local runtime) using current official documentation, and start `TECHNOLOGY_COMPARISON.md`.

## 13. Git workflow

Committed to the Phase 0 branch: `docs(phase-0): add project plan with phases, acceptance criteria and risk register`.

---

### Likely interview questions from this task

- *How did you scope the project?* — 12 phases with an MVP line after Phase 5, so a working product exists early and later modules are optional.
- *How do you know a phase is done?* — Every phase has measurable acceptance criteria, recorded in `PROJECT_STATUS.md` with test results.
- *What was your biggest risk?* — Dependence on free LLM tiers. It's mitigated by the provider interface, at least two candidate providers, caching, and an optional local model.
- *Why build a console app first?* — It isolates the hardest part (structured LLM output plus TTS) before adding networking and UI.
