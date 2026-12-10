# Phase 6, Task 3 — Voice per Lesson and Preview

## 1. Concept
A student picks a persona (say Ravi) for a lesson. The choice is checked, **stored with the lesson**, and used for every spoken part, including tutor answers later. A **preview** lets them hear a voice before choosing.

## 2. Architecture
```mermaid
flowchart LR
    UI["settings (Task 5)"] -->|GET /voices, /voices/id/preview| VR["voice_routes"] --> VP["VoicePreviewService (cache)"] --> TTS
    UI -->|POST /lessons voice| LS["LessonService: VoiceLibrary::resolve"] --> DB[("lessons.voice")]
    DB --> TS["TutorService answers"] --> TTS["TTS engine"]
    LS --> TTS
```

## 3. Workflow
`POST` → `resolve(voice, language)` (empty → default; unknown or wrong language → 400) → store id → job speaks with its speaker and speed → `GET` shows `voice`.

## 4. Technology
SQLite migration v3 (`ALTER TABLE … ADD COLUMN voice TEXT NOT NULL DEFAULT ''`), the existing audio store.

## 5. Files
`src/domain/voice.*` (`resolve`, `sample_text`), `src/services/voice_preview.*`, `src/api/voice_routes.*`, `lesson_service.*`, `tutor_service.cpp`, `sqlite_lesson_repository.cpp`, tests `voice_test.cpp`, `lesson_service_test.cpp`, `lesson_routes_test.cpp`, `tutor_service_test.cpp`.

## 6. Complete code
In the repository.

## 7. Important code explained
- **Store the id, not "default":** a lesson made today keeps `en-maya` even if the library's default changes later. Old rows (empty) fall back to the language's default when read.
- **Validate before work:** a bad voice is refused before the lesson row is created or the model is called (test: no new row, no LLM request).
- **Preview text is ours:** `sample_text` lives in the library; the endpoint takes only a voice id, so there is nothing for a student to inject into the speech engine.
- **Cache:** one synthesis per voice; later previews return the stored file.
- **Migrations never edited:** v3 is appended; tested on a real database made by the previous build.

## 8. Run
```powershell
curl http://127.0.0.1:8080/api/v1/voices
curl http://127.0.0.1:8080/api/v1/voices/hi-asha/preview
curl -X POST http://127.0.0.1:8080/api/v1/lessons -H "content-type: application/json" -d '{"notes":"ओम का नियम","language":"hi","voice":"hi-ravi"}'
```

## 9. Expected output
`preview` → `{"voice":"hi-asha","audio_url":"/api/v1/audio/….wav","duration_ms":4600}`; the lesson JSON shows `"voice":"hi-ravi"`.

## 10. Debug common problems
- 400 "does not speak 'en'": the voice's language differs from the lesson's.
- 502 on preview: no speech model, or Hindi without espeak-ng.
- Old lesson has no voice: it shows the language's default; that is expected.

## 11. Test
`podclass_unit_tests --gtest_filter='Voice*:LessonService.*Voice*:LessonRoutes.*Voice*:TutorService.*Voice*:SqliteLessonRepository.*'`

## 12. Connection to next module
Task 4 makes the *text* right for the language: Hindi and Hinglish rules in the lesson and answer prompts, and checks that Hindi text is really in Devanagari.

## 13. GitHub workflow
Commit `Phase 6 Task 3: voice per lesson and preview` on `main`; CI Windows + Linux.
