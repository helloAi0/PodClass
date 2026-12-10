# Phase 6, Task 1 — Voice Library and the Hindi Speech Path

## 1. Concept
A **voice** is a named persona (Asha, Ravi, Maya…) on top of one speaker of the speech model. The library lists them with language, default speed and a licence row. Before building it we had to find out whether Hindi can be spoken at all with free parts, because the engine we use stopped converting text to phonemes itself.

## 2. Architecture
```mermaid
flowchart LR
    UI["Settings (Task 4)"] -->|GET /voices| VR["voice_routes"] --> VL["VoiceLibrary (static table)"]
    VL -.speaker ids.-> ENG["Kokoro multi-lang v1.0 (Task 2)"]
    HI["Hindi text"] --> ES["espeak-ng process → IPA"] --> ENG
```

## 3. Workflow of the spike
Read ADR → download package → read model's own speaker list → try espeak-ng → feed IPA codepoints to the C API → check tokens → check audio is not silent. Each step was a measurement, not a guess.

## 4. Technology
sherpa-onnx 2.0.3 C API (`phoneme_codepoints`), espeak-ng 1.51 (GPL-3.0, separate process), Kokoro v1.0 (Apache-2.0).

## 5. Files
`src/domain/voice.{hpp,cpp}`, `src/api/voice_routes.{hpp,cpp}`, `tests/unit/voice_test.cpp`, `docs/adr/0007-hindi-speech-path.md`, `LICENCE_INVENTORY.md` §5a, `API_SPECIFICATION.md`.

## 6. Complete code
In the repository.

## 7. Important code explained
- **Speaker numbers are data from the model** (`speaker_names` metadata): 3 af_heart, 24 bm_daniel, 31–34 Hindi. A test pins them; the engine will check the count (54) at load so a changed model cannot silently speak with a different voice.
- **Licence test:** `EveryVoiceHasALicenceRowInTheInventory` reads `LICENCE_INVENTORY.md` and fails if a voice, its model speaker or licence key has no row. That is the acceptance criterion as a test.
- **No cloning by design:** the table is static; there is no endpoint or parameter that takes audio.
- **`available`:** the app asks the server what it can really speak instead of discovering it when a lesson fails.

## 8. Run
`ctest -R Voice` (or `podclass_unit_tests --gtest_filter=Voice*`).

## 9. Expected output
6 tests pass. `GET /api/v1/voices` lists six voices; `available` is true only for English until Task 2.

## 10. Debug common problems
- "LICENCE_INVENTORY.md not found": the `PODCLASS_REPO_DIR` compile definition points at the repo root.
- Hindi sentence has silent/missing sounds: an IPA symbol is absent from `tokens.txt`; compare the espeak output with the token file.

## 11. Test
Unit tests above; spike numbers in ADR 0007.

## 12. Connection to next module
Task 2 loads the multi-language model, adds the espeak-ng phonemiser behind an interface and lets the engine speak Hindi; Task 3 teaches the prompts Hindi and Hinglish.

## 13. GitHub workflow
Commit `Phase 6 Task 1: voice library and Hindi speech ADR` on `main`; CI.
