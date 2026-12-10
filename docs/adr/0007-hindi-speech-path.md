# ADR 0007 — How PodClass speaks Hindi

- **Status:** accepted (9 December 2026), spike verified; listening quality **not** verified
- **Context:** Phase 6 needs a Hindi voice, free and legally usable. Phase 0 named two candidates: Piper `hi_IN` voices and Kokoro v1.0 Hindi voices. Piper's per-voice `MODEL_CARD` (a gate, G7) could not be read from this environment: the page is not reachable from the shell and the web fetch tool only returned the collection licence (MIT) and a commit title. Without reading the card, the voice's training-data terms are unknown, so by our own policy it stays blocked.
- **Facts found by experiment (not assumed):**
  1. The sherpa-onnx 2.0.3 prebuilt **no longer phonemises text with espeak-ng** (`data_dir` is "ignored since v2.0.0"); the lexicon covers English and Chinese only. Hindi text therefore cannot be spoken by passing Devanagari to it.
  2. Its API accepts **pre-phonemised input** (`phoneme_codepoints`). `espeak-ng -v hi -q --ipa` turns Devanagari into IPA; **every IPA symbol it produced for a test sentence exists in Kokoro's `tokens.txt`**.
  3. With the Kokoro multi-language package (Apache-2.0, 54 voices; Hindi = speakers 31–34), that path produced a 4.4 s, non-silent 24 kHz waveform for a 10-word Hindi sentence on this CPU.
- **Decision:** Hindi (and Hinglish, see below) is spoken by **Kokoro v1.0 multi-language + espeak-ng as a separate process** that turns text into IPA; our server passes the codepoints to the engine. English keeps using the lexicon path.
- **Why a separate process:** espeak-ng is **GPL-3.0**. Running it as its own executable keeps GPL code out of the PodClass binary (it is only invoked, not linked). It stays server-side only; the web app and phone apps contain none of it. If espeak-ng is missing the server speaks English only and reports Hindi as unavailable (the lesson then stays text-only, as today).
- **Consequences / costs:** one extra install on the server (`espeak-ng`; on Windows the project's own installer); a process launch per sentence (to be measured); 350 MB model instead of 330 MB (English v0.19 is replaced, English voices change to the v1.0 set); Windows needs a CI check.
- **Not decided here / risks:** Hindi quality (Kokoro's authors grade Hindi "C"). The 5-lesson native-speaker test in Phase 6 decides whether this stays the default. Piper `hi_IN` remains a fallback candidate once its model card has been read by a human.
- **Hinglish:** display text in Roman script; the spoken text is passed to the Hindi voice. How well espeak reads Roman Hinglish is an open question (Task 3).
- **Voice names:** personas have our own names (Maya, Daniel, Asha, Meera, Ravi, Kabir); the model's speaker names are provenance only. There is no cloning path (SECURITY_AND_PRIVACY.md).
