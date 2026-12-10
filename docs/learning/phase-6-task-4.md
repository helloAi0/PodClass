# Phase 6, Task 4 — Hindi and Hinglish Text

## 1. Concept
Choosing "Hindi" is a promise about the *text*, not just the voice. A model may answer in English, or write Hindi in Latin letters, and the Hindi voice would then read it wrongly. We tell the model the rules per language and **check the script of the letters**; one repair attempt is allowed.

## 2. Architecture
```mermaid
flowchart LR
    P["language rule in prompt"] --> LLM --> J["lesson JSON"] --> LC["language_check"]
    LC -->|ok| OK["store + speak"]
    LC -->|wrong script| R["one repair request (reasons)"] --> LLM2["LLM"] --> LC2["check again"] -->|still wrong| F["lesson fails"]
```

## 3. Workflow
`generate()` → parse → `find_language_problems` → (repair once) → store. Tutor answers: `spoken_text_fits_language` else text-only.

## 4. Technology
Unicode ranges only (Devanagari U+0900–097F without digits and dandas; Latin letters), no language-detection library.

## 5. Files
`src/services/language_check.{hpp,cpp}`, `lesson_prompt.cpp`, `answer_prompt.cpp`, `explanation_engine.cpp`, `tutor_service.cpp`, tests `language_check_test.cpp`, `explanation_engine_test.cpp`, `tutor_service_test.cpp`, fixture `sample_lesson.hpp` (now Hindi/Hinglish samples).

## 6. Complete code
In the repository.

## 7. Important code explained
- **Hinglish has two texts.** Measured: espeak-ng's Hindi voice reads `aaj hum dekhenge` with English rules. So `display_text` is Roman Hinglish (readable, what Hinglish is) and `spoken_text` is the same sentences in Devanagari. English terms stay Latin in both; espeak voices them in English.
- **Script, not meaning.** The check counts letters by script; it cannot tell good Hindi from bad. That is why it is cheap and deterministic.
- **Thresholds:** spoken ≥ 50 % Devanagari (technical terms allowed); English ≤ 5 % Devanagari; Hinglish display ≤ 15 % Devanagari; text with fewer than 12 letters is not judged (equations, one-word titles). `$$…$$` and code fences are skipped.
- **Fail rather than speak wrongly:** after the one repair, a still-wrong lesson is an error, not a bad recording.
- **Answers degrade softly:** a wrong-script answer is still shown, just not spoken.

## 8. Run
`podclass_unit_tests --gtest_filter='ScriptCounts*:Devanagari*:Spoken*:LanguageProblems*:LessonPrompt*:EngineFixture*:TutorService.*Script*'`

## 9. Expected output
All pass; a real Hindi lesson has Devanagari `spoken_text`; a Hinglish lesson has Roman `display_text` and Devanagari `spoken_text`.

## 10. Debug common problems
- Lesson fails "not in the requested language": the model ignored the rule twice; try another model or look at the thresholds.
- English words flagged: a very short Hindi sentence with many English terms may fall under 50 %; lower the threshold only with evidence.

## 11. Test
Above; the real-model behaviour is on your checklist for Phase 6.

## 12. Connection to next module
Task 5 adds the settings screen (language, voice, preview) to the web app.

## 13. GitHub workflow
Commit `Phase 6 Task 4: Hindi and Hinglish text rules` on `main`.
