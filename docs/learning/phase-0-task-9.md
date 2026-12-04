# Phase 0, Task 9 — Security and Privacy (SECURITY_AND_PRIVACY.md)

Study notes in the 13-step teaching format.

---

## 1. The concept — "What is a threat model?"

A threat model answers four questions: **What are we protecting? Who might attack it? How? What stops them?**

We use **STRIDE** to make sure no category is forgotten:

- **S**poofing (pretending to be someone else)
- **T**ampering (changing data you shouldn't)
- **R**epudiation (doing something with no trace)
- **I**nformation disclosure (data leaking)
- **D**enial of service (making the service unusable)
- **E**levation of privilege (gaining powers you shouldn't have)

Because PodClass is built on an LLM, we also map the **OWASP Top 10 for LLM Applications (2025)**.

## 2. The architecture result

Four trust boundaries:

- **TB1** — browser → gateway
- **TB2** — uploads → upload pipeline
- **TB3** — LLM/OCR/STT output → validation
- **TB4** — what we send *out* to cloud providers

Seven principles: secrets stay on the server, everything external is untrusted, data minimisation, tell the student where data goes, a private path always exists, defence in depth, fail closed.

## 3. The workflow (an upload, securely)

Photo arrives → check extension, size and magic bytes → discard the filename and use a random ID → apply EXIF orientation, then decode and **re-encode** (strips GPS and hidden payloads) → store outside the web root → OCR → wrap the text as `<source_material>` data in the prompt → validate the LLM JSON → render as text + KaTeX only.

## 4. Key decisions

| Topic | Decision |
| :--- | :--- |
| Prompt injection | Layered: role separation, `<source_material>` delimiters, JSON schema, **no tools for the model**, output checks, per-user blast radius, test set |
| LLM output | Never rendered as HTML; KaTeX `trust: false` |
| Uploads | OWASP cheat sheet: allow-list, signature, random names, re-encode images, size limits |
| Auth (ADR 0006) | Local: none, bound to `127.0.0.1`. Hosted: Argon2id passwords + HttpOnly/Secure/SameSite cookies + CSRF header |
| Cost abuse (LLM10) | Input caps, segment caps, per-user daily budgets, timeouts, cancellation |
| Privacy | Retention table; photos and audio deleted after use; notice about Gemini free-tier data use; Private mode; export and delete |
| Law | India's DPDP Rules 2025: notice, safeguards, breach notification, erasure, children; v1 hosted mode is 18+ |

## 5–6. Files created

```text
SECURITY_AND_PRIVACY.md             # threat model, controls, privacy, DPDP mapping, test checklist
docs/adr/0006-authentication.md     # auth decision record
docs/learning/phase-0-task-9.md     # these notes
```

## 7. Important ideas explained

- **Why prompt injection can't be fully "fixed".** The model reads instructions and data in the same channel, so we **limit the damage** instead. The model has no tools, cannot see other users' data, and must output a fixed schema. A successful injection can only change wording in the attacker's own lesson.
- **"Excessive agency" avoided by design.** The less an LLM is allowed to *do*, the less an attacker can make it do.
- **HttpOnly cookies.** JavaScript can't read them, so even if an XSS bug existed, the session token couldn't be stolen by script.
- **Re-encoding images** is stronger than checking them: whatever hidden content the original had, the new file contains only pixels.
- **Fail closed.** If a check can't decide, reject. A rejected valid upload is annoying; an accepted malicious one is a breach.
- **DPDP timeline.** Rules notified 14 Nov 2025; substantive duties from 13 May 2027. We design for them now.

## 8–9. Running it

Nothing to run yet. Each control becomes code and a test in the phase that builds that feature (uploads in Phase 7, auth in Phase 10). The full checklist runs in Phase 11.

## 10. Common problems (to expect later)

- **CORS errors in the Capacitor app** → add the Capacitor origin to the allow-list; never use `*`.
- **Sideways photos after stripping EXIF** → apply orientation *before* stripping.
- **CSP blocks KaTeX fonts** → serve the fonts from our own origin.

## 11. Testing

The trust-boundary diagram renders with `mmdc`. External facts link to OWASP and DPDP sources checked on 4 Dec 2026. A 12-item security checklist is defined for Phase 11.

## 12. What comes next

**Phase 0, Task 10:** `LICENCE_INVENTORY.md`. It confirms every licence marked † and records the GPL espeak-ng finding and per-voice model-card licences.

## 13. Git workflow

Commit: `docs(phase-0): add security and privacy threat model and auth ADR`.

---

### Likely interview questions

- *How do you stop prompt injection?* — You can't fully. We layer role separation, delimiters, a strict output schema and output validation, and crucially give the model no tools and no cross-user data, so an injection can only affect the attacker's own lesson.
- *Where are API keys kept?* — Only in backend environment variables. CI scans the web bundle and APK for key patterns.
- *How do you handle uploads safely?* — Allow-list, magic-byte check, size and pixel limits, random filenames, storage outside the web root, and re-encoding images, which also strips GPS metadata.
- *What about privacy law?* — We map India's DPDP Rules 2025: plain-language notice, safeguards, breach notification, erasure, and parental consent for children. v1 hosted mode is 18+.
- *What is STRIDE?* — Spoofing, Tampering, Repudiation, Information disclosure, Denial of service, Elevation of privilege: a checklist for threat modelling.
