# Phase 8, Task 1 — Podcast domain, script validator and host voices

## 1. Concept
A podcast episode is a *script*: an ordered list of turns, each spoken by one host. The model writes the script; our code decides whether it is acceptable. We never trust model output, so a validator checks it before anything is voiced.

## 2. Architecture
`domain/podcast` (roles, script, voice assignment) has no I/O. `services/podcast_validator` turns JSON text into a checked `PodcastScript`. Later tasks add the prompt (Task 2), storage and API (Task 3) and audio rendering (Task 4).

## 3. Workflow
LLM JSON text -> `parse_script` -> JSON shape check -> `find_script_problems` -> either a script or a `ParseError` listing every problem (used later to ask the model to repair).

## 4. Technology
C++20, nlohmann::json, GoogleTest. No new dependencies.

## 5. Files
`src/domain/podcast.{hpp,cpp}`, `src/services/podcast_validator.{hpp,cpp}`, `tests/unit/podcast_test.cpp`, new voice `en-eli` in `src/domain/voice.cpp` and `LICENCE_INVENTORY.md`.

## 6. Code
See the files above. Rules enforced: 2 or 3 hosts; language `en` or `hi` (Hinglish podcasts are deferred); 6–120 turns; at most 4500 words; no markup, links, equations or stage directions; nobody speaks twice in a row; no repeated turns; the presenter opens and closes; each host speaks at least twice; text matches the script of the language.

## 7. Important code explained
- `assign_host_voices`: voices you choose come first (must exist, speak the language and be distinct); the rest get role defaults or the next unused voice, so three hosts always sound different.
- Student turns may be short ("Really?") because that is natural; other hosts must say at least 3 words, which stops filler.

## 8. Run
`cmake --build build --target podclass_unit_tests` then `podclass_unit_tests --gtest_filter='Podcast*'`.

## 9. Expected output
All podcast tests pass; the full suite reported 429 passed, 26 integration passed (ASan/UBSan, GCC).

## 10. Debug
- "presenter must speak last": the closing turn must be the presenter.
- "same speaker as the turn before": merge adjacent turns.
- Voice errors: pick a voice that speaks the language and is not used by another host.

## 11. Test
`tests/unit/podcast_test.cpp` covers roles, voice assignment (defaults, choices, clashes, wrong language), every validator rule, Hindi, JSON round trip and the model schema.

## 12. Next module
Task 2 builds the prompt and generation engine that produces scripts this validator accepts.

## 13. GitHub
Commit "Phase 8 Task 1" on `main` after the secret scan.
