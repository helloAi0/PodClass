# Phase 7, Task 4 — Photo Review Screen

1. **Concept.** OCR output is a suggestion. The student must look at what the computer read, especially the parts it was unsure about, before anything is taught.
2. **Architecture.** `PhotoNotes` (upload → read → review state machine) inside `InputPage`; `PhotoReview` (pure checking rules and editing); API client methods `uploadImage/readImage/deleteImage/imageUrl`.
3. **Workflow.** choose file → browser checks type/size → upload → read (language + orientation) → review → "Use this text" → text appended to notes → photo deleted.
4. **Technology.** React state, `<input type=file capture>`, raw `Blob` body, AbortController, Testing Library, Playwright with a mock backend.
5. **Files.** `src/photo/PhotoNotes.tsx`, `PhotoReview.tsx`, tests, `api/client.ts`, `api/types.ts`, `e2e/mock-backend.mjs`.
6. **Code.** See files.
7. **Key ideas.** The gate: flagged blocks must be checked or edited (editing counts as checking). Removing a part removes its flag. Unknown confidence is treated as low. Cleanup in every exit path (use, discard, failure, unmount). Bundle guard: the frontend must not even mention backend variable names, and it caught my own error message.
8. **Run.** `npm run build && npx playwright test`
9. **Expected.** 11 passed (e2e), 176 passed (unit).
10. **Debug.** "needs a Gemini key" → server has no vision model; strict-mode error on `getByLabel("Your notes")` → another label contains the same words (renamed ours).
11. **Test.** `PhotoReview.test.tsx`, `PhotoNotes.test.tsx`, e2e photo journey.
12. **Next.** Task 5: microphone recording and speech-to-text for spoken questions.
13. **GitHub.** "Phase 7 Task 4: photo review screen".
