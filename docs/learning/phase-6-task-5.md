# Phase 6, Task 5 — Web Settings: Language, Voice, Preview

1. **Concept.** The learner picks the language and a synthetic voice on the input form and can hear a short sample before spending time on a lesson.
2. **Architecture.** `InputPage` → `ApiClient.getVoices/previewVoice` → `/api/v1/voices`, `/voices/{id}/preview`. `useVoicePreview` owns one audio element. `storage/preferences.ts` remembers choices in localStorage (never keys).
3. **Workflow.** Load voices on mount → filter by language (Hinglish → Hindi voices) → optional preview → `POST /lessons` with `voice` only if chosen → save preferences.
4. **Technology.** React 19, TypeScript strict, Vitest + Testing Library, Playwright with the mock backend.
5. **Files.** `src/pages/InputPage.tsx`, `src/tutor/useVoicePreview.ts`, `src/storage/preferences.ts`, `src/api/{client,types}.ts`, `e2e/mock-backend.mjs`, tests.
6. **Code.** See those files.
7. **Key ideas.** A stale preview reply is ignored by a run counter; a remembered voice that no longer exists is silently dropped; a failed voice list hides the picker instead of blocking lessons; the preview URL goes through `api.audioUrl`, which only accepts our own `/api/v1/audio/<hash>.wav` paths.
8. **Run.** `cd frontend && npm run build && npx playwright test`.
9. **Expected.** `159 passed` (unit), `9 passed` (e2e).
10. **Debug.** No voice list → server older than Task 1 or unreachable. Greyed voice → model not installed. Preview error 502 → no speech model.
11. **Test.** `InputPage.test.tsx` (4 new), `preferences.test.ts`, e2e journey.
12. **Next.** Task 6: five Hindi sample lessons and a rating protocol for a native speaker.
13. **GitHub.** Commit to `main`: "Phase 6 Task 5: web language and voice picker".
