# Phase 0, Task 10 — Licence Inventory (LICENCE_INVENTORY.md)

Study notes in the 13-step teaching format.

---

## 1. The concept — "Why do licences matter for a student project?"

Every library, model and voice you use comes with a licence: the rules for using and sharing it. Ignore them and you might be unable to publish your app, or be forced to change its licence. The three families:

- **Permissive** (MIT, BSD, Apache-2.0, ISC): use freely and keep the copyright notice. Apache-2.0 also requires keeping `NOTICE` files.
- **Copyleft** (GPL): if you *distribute* a program containing GPL code, you must offer the whole program under the GPL, with source.
- **Restricted** (non-commercial, revenue thresholds, "research only"): often found on AI **model weights**. We avoid these.

## 2. The result

| Where it runs | Licences found | Status |
| :--- | :--- | :--- |
| Backend server | MIT, Apache-2.0, BSD, ISC + **espeak-ng GPL-3.0** (transitive) | OK: server-side only |
| Web app and mobile apps | MIT only (React, KaTeX, Capacitor) | ✅ Clean |
| Dev tools | MIT, Apache-2.0, BSD-3 | Not shipped |
| Models and voices | Apache-2.0 (Kokoro, Tesseract data), MIT (Whisper, Silero VAD) | ✅; Piper Hindi voice and local LLM: **gated** |

## 3. The workflow (how we checked)

For 35 projects we fetched the actual `LICENSE`/`COPYING` file from the official GitHub repository (a blob-filtered `git clone` downloads just that one file), then identified the licence from its text. This is more reliable than badges or blog posts. All 35 matched what we expected.

## 4. Key findings

- **No GPL code reaches users' devices.** The web and mobile apps use only MIT libraries.
- **espeak-ng is GPL-3.0** and sits inside the TTS phonemiser. It's fine because TTS runs on the server and running a service is not "distribution". Publishing a server binary would need GPL-3.0 terms and source, which we already provide.
- **New rule:** moving TTS *on-device* in the mobile apps requires a licence review first.
- **Model weights can have their own licence**, separate from the code. Piper's collection is MIT, but each voice's `MODEL_CARD` can differ. So the Hindi voice is **blocked until its card is read**.

## 5–6. Files created

```text
LICENCE_INVENTORY.md                # policy, all components, models, services, GPL analysis, obligations
docs/learning/phase-0-task-10.md    # these notes
```

`TECH_STACK.md` was updated: the † licences are now confirmed.

## 7. Important ideas explained

- **Distribution vs use.** GPL obligations start when you give someone a copy of the program. AGPL extends this to people using it over a network, which is why AGPL is on our "not allowed" list.
- **License compatibility.** MIT code can go *into* a GPL program, but GPL code can't go into an MIT-only program without making the whole thing GPL.
- **Transitive dependencies.** You must check what your dependencies depend on (Kokoro → espeak-ng).
- **Gates.** Some items can't be decided until later (the local LLM model). We record them as blocked, with the phase where they must be cleared.

## 8–9. Running it

Nothing to run. In Phase 10 we generate `THIRD_PARTY_NOTICES.md` from this file and show it on the app's About screen.

## 10. Common problems

- **"The repo says MIT, so the model is MIT."** Not necessarily: check the weights' licence on the model card.
- **Forgetting `NOTICE` files** when distributing Apache-2.0 components.

## 11. Testing

35 licence files fetched and identified automatically; every result matched the expected licence. Unverifiable items (SQLite, CMake, Node.js, MSVC, Piper Hindi voice, local GGUF model) are marked with the phase that confirms them.

## 12. What comes next

**Phase 0, Task 11:** the final review. Check that every decision in ARCHITECTURE.md §12 is made, that every Phase 0 acceptance criterion passes, and that documents agree with each other, then close Phase 0.

## 13. Git workflow

Commit: `docs(phase-0): add licence inventory with verified licences and GPL analysis`, pushed directly to `main`.

---

### Likely interview questions

- *How did you handle licensing?* — A written policy (permissive OK; GPL server-side only; non-commercial weights rejected), and every component verified from its actual licence file.
- *Any GPL issues?* — espeak-ng inside the TTS phonemiser. It's server-side, so serving users isn't distribution; mobile apps contain no GPL code; on-device TTS would trigger a review.
- *Code licence vs model licence?* — They're separate. Surya's code is Apache-2.0, but its weights have a revenue threshold, so we rejected it.
