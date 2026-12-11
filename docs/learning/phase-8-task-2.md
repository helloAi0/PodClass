# Phase 8, Task 2 — Podcast script prompt and generation engine

## 1. Concept
The engine turns notes into a multi-host script. It asks the model for JSON, checks it with the Task 1 validator, and if the check fails it asks once more, listing the problems in plain words. A bad script never reaches the speech engine.

## 2. Architecture
`PodcastEngine` (services) uses `ILLMProvider` (any provider or the fallback chain), `podcast_schema_for_llm`, `parse_script`. Same shape as `ExplanationEngine`, so providers, fallback and cancellation behave identically.

## 3. Workflow
notes -> `validate_request` (no LLM call on bad input) -> system prompt (roles, rules, word budget) + notes wrapped in `<source_material>` -> LLM -> `parse_script` -> on problems one repair call -> `GeneratedPodcast`.

## 4. Technology
C++20, existing LLM provider interface, GoogleTest with `FakeLlmProvider`.

## 5. Files
`src/services/podcast_engine.{hpp,cpp}`, `tests/unit/podcast_engine_test.cpp`.

## 6. Code
See the files. Options: language `en`/`hi`, 2 or 3 hosts, 1–30 minutes.

## 7. Important code explained
- Word budget = minutes x 150 (`kPodcastWordsPerMinute`). 150 is a starting value; Task 4 measures real speech and calibrates it.
- Hard cap: the validator rejects scripts over 150 % of the budget (and the repair is told why). Scripts between 75 % and 125 % set `near_target = true`; outside that they are returned but flagged, so the app can tell the user the episode will be shorter or longer.
- Prompt-injection: notes are data, tags neutralised, rules only in the system instruction, output forced into a schema and validated, model has no tools.
- Rules sent to the model: no filler, alternate speakers, presenter opens and closes, spoken text only.

## 8. Run
`podclass_unit_tests --gtest_filter='Fx.*'` (the engine fixture).

## 9. Expected output
9 engine tests pass; the full unit suite passes.

## 10. Debug
- ParseError "still invalid after one repair": read the listed problems; usually the model repeated a speaker or ended on the wrong host.
- Episode too short/long: check `near_target` and `target_words` in the result.

## 11. Test
Valid first answer (1 call), repair with problems listed, failure after repair, bad requests make no call, injection in notes, prompt content for 2 and 3 hosts and Hindi, budget flag and cap, provider errors and cancellation.

## 12. Limits (honest)
Only tested against a fake model. How well a real model follows "no filler" and the word budget is not measured yet; it needs your Gemini key.

## 13. Next module
Task 3 stores episodes (migration v4) and adds the create/get/edit endpoints.

## 14. GitHub
Commit "Phase 8 Task 2" on `main` after the secret scan.
