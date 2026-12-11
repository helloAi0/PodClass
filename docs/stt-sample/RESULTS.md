# Speech-to-text word error rate — first measurement

- **Date:** 11 December 2026 · **Engine:** sherpa-onnx offline Whisper `tiny.en` (int8), CPU, 2 threads, this sandbox
- **Run with:** `make_synthetic.py` then `measure_wer.py` (both in this folder); raw rows in `results-whisper-tiny-en.json`
- **Language:** English only. **No Hindi or Hinglish measurement exists** (no multilingual model was run).

| Condition | Files | Reference words | Errors | WER | Speed (audio ÷ time) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| Synthetic speech, voice Maya | 12 | 90 | 4 | 4.4 % | 7.3× |
| Synthetic speech, voice Daniel | 12 | 90 | 4 | 4.4 % | 9.0× |
| Synthetic, Maya + white noise (about 10 dB) | 12 | 90 | 11 | 12.2 % | 7.9× |
| Human reading (LibriSpeech, 2 clips) | 2 | 66 | 3 | 4.5 % | 10.7× |
| **All** | **38** | **336** | **22** | **6.5 %** | |

## How to read this honestly
- **The set is tiny and easy.** 12 short study questions (336 words in total) spoken by our own synthetic voices, plus two clips of people reading books aloud. It says nothing about students speaking spontaneously, accents, fast speech, a bad laptop microphone or a noisy room. Treat 4–5 % as a best case, not a promise.
- **Synthetic speech flatters the recogniser.** Only the two LibriSpeech clips are human; their 3 errors are all spelling or normalisation differences (see below), not misheard words, but two clips prove very little.
- **The measure is strict and a little unfair in two places.** Numerals are not normalised (Whisper wrote "2" for "two": 2 of the errors), and the reference spells "dishonoured" and "for ever" the British way while the model wrote "dishonored" and "forever" (3 of the errors). Without those, the clean-condition error count is lower; we report the raw numbers anyway.
- **The real findings are about names and technical terms.** The recogniser dropped **"Ohm's"** ("what is law?") in every clean run and **"Newton's"** ("example of second law") in all three conditions, turned "chloroplast" into "chloroplasts", and in noise heard "what is love?" for "what is Ohm's law?". These errors change the meaning of the question, which is exactly why the transcript is shown and editable before it is asked (ADR 0003).
- **Noise roughly triples the error rate** (4.4 % → 12.2 %) with this small model.
- **Speed:** 7–11× faster than real time with 2 CPU threads, so a 10-second question is read in about 1 to 1.5 seconds.

## What was not measured (open)
Hindi and Hinglish; larger models (`small`, `medium`); the Groq cloud option from ADR 0003; spontaneous speech; accents; phone microphones; second runs for variance (the numbers above are one run; Whisper decoding here is greedy, so a repeat should match, but it was not repeated).

## Ideas to try next (not done)
A larger multilingual model; passing the lesson's own words to the recogniser as a hint, so "Ohm's" and "chloroplast" are likelier; showing the student which words the recogniser was unsure of (as the photo screen does).
