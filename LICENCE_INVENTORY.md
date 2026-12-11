# PodClass Licence Inventory

Every piece of third-party software, model, voice and service PodClass depends on, with its licence and what that licence requires of us. **Nothing is added to the project until it has a row here.**

*Checked: 4 December 2026.* Software licences were confirmed by fetching each project's own `LICENSE`/`COPYING` file from its official GitHub repository and identifying the licence from the text. Rows marked **(page)** were confirmed from an official web page instead (see TECHNOLOGY_COMPARISON.md sources). **This is an engineering summary, not legal advice.**

PodClass's own code is **MIT** ([LICENSE](LICENSE)).

---

## 1. Licence Policy

| Category | Licences | Rule |
| :--- | :--- | :--- |
| ✅ **Permissive**: use freely | MIT, BSD-2/3-Clause, Apache-2.0, ISC, BSL-1.0, Zlib, public domain | Keep copyright notices; for Apache-2.0 also keep `NOTICE` files and state changes |
| ⚠️ **Weak copyleft** | LGPL, MPL-2.0 | Allowed only with dynamic linking / unmodified files; needs review first |
| ⚠️ **Strong copyleft** | GPL-2.0/3.0 | **Server-side only**, documented here; never inside the web bundle or mobile apps |
| ❌ **Not allowed** | AGPL (network clause), non-commercial (CC-BY-NC etc.), revenue-threshold or "research only" model licences, unclear/no licence | Rejected. For example, Surya's weights (ADR 0004) |
| 🔍 **Model and voice weights** | Licence of the **weights** *and* the **training data** | Read the model card for every model and voice before use; check voice consent (no imitation of real people) |

---

## 2. Backend (C++), shipped inside the server

| Component | Role | Licence | Verified from |
| :--- | :--- | :--- | :--- |
| cpp-httplib | HTTP server, SSE, HTTPS client | **MIT** | `yhirose/cpp-httplib/LICENSE` |
| OpenSSL 3 | TLS | **Apache-2.0** | `openssl/openssl/LICENSE.txt` |
| nlohmann/json | JSON | **MIT** | `nlohmann/json/LICENSE.MIT` |
| json-schema-validator (pboettch) | LLM output validation | **MIT** | `pboettch/json-schema-validator/LICENSE` |
| valijson *(fallback)* | Schema validation | **BSD-2-Clause** | `tristanpenman/valijson/LICENSE` |
| SQLiteCpp | SQLite wrapper | **MIT** | `SRombauts/SQLiteCpp/LICENSE.txt` |
| SQLite | Database engine | **Public domain** | sqlite.org (well known; re-confirm in Phase 1) |
| spdlog | Logging | **MIT** | `gabime/spdlog/LICENSE` |
| libsodium | Argon2id password hashing (hosted mode) | **ISC** | `jedisct1/libsodium/LICENSE` |
| libpqxx *(Phase 10)* | PostgreSQL client | **BSD-3-Clause** | `jtv/libpqxx/COPYING` |
| sherpa-onnx | TTS, STT, VAD runtime | **Apache-2.0** | `k2-fsa/sherpa-onnx/LICENSE` |
| **espeak-ng** *(transitive, via Piper/Kokoro phonemisation)* | Text → phonemes | **GPL-3.0** | `espeak-ng/espeak-ng/COPYING` |
| llama.cpp | Optional local LLM server (separate process) | **MIT** | `ggml-org/llama.cpp/LICENSE` |
| whisper.cpp *(contingency)* | Local STT | **MIT** | `ggml-org/whisper.cpp/LICENSE` |
| Tesseract 5 | Offline OCR | **Apache-2.0** | `tesseract-ocr/tesseract/LICENSE` |
| Drogon *(possible future migration)* | Async HTTP | **MIT** | `drogonframework/drogon/LICENSE` |
| piper1-gpl *(not used; for reference)* | Piper engine | **GPL-3.0** | `OHF-Voice/piper1-gpl/COPYING` |

## 3. Frontend and mobile, shipped to users' devices

**Rule: only permissive licences here.** No GPL code may be bundled into the web app or the mobile apps.

| Component | Role | Licence | Verified from |
| :--- | :--- | :--- | :--- |
| React | UI | **MIT** | `facebook/react/LICENSE` |
| KaTeX | Math rendering | **MIT** | `KaTeX/KaTeX/LICENSE` |
| Capacitor | Native shells | **MIT** | `ionic-team/capacitor/LICENSE` |

## 4. Development tools, not shipped to users

| Tool | Licence | Verified from |
| :--- | :--- | :--- |
| TypeScript | **Apache-2.0** | `microsoft/TypeScript/LICENSE.txt` |
| Vite | **MIT** | `vitejs/vite/LICENSE` |
| Vitest | **MIT** | `vitest-dev/vitest/LICENSE` |
| Playwright | **Apache-2.0** | `microsoft/playwright/LICENSE` |
| React Testing Library | **MIT** | `testing-library/react-testing-library/LICENSE` |
| ESLint | **MIT** | `eslint/eslint/LICENSE` |
| typescript-eslint | **MIT** | `typescript-eslint/typescript-eslint/LICENSE` |
| Prettier | **MIT** | `prettier/prettier/LICENSE` |
| GoogleTest / gMock | **BSD-3-Clause** | `google/googletest/LICENSE` |
| vcpkg | **MIT** | `microsoft/vcpkg/LICENSE.txt` |
| Ninja | **Apache-2.0** | `ninja-build/ninja/COPYING` |
| gitleaks | **MIT** | `gitleaks/gitleaks/LICENSE` |
| CMake | BSD-3-Clause (well known; repo is hosted on Kitware's GitLab, re-confirm in Phase 1) | — |
| Node.js | MIT (well known; re-confirm in Phase 1) | — |
| MSVC / Visual Studio Build Tools | Microsoft licence terms (free Build Tools licence; read at install in Phase 1) | — |

Development tools don't end up in what we ship, so their licences only affect *using* them, not distributing PodClass.

## 5. Models and Voices

| Model / voice | Used for | Weights licence | Verified from | Status |
| :--- | :--- | :--- | :--- | :--- |
| Kokoro-82M (English voices) | TTS | **Apache-2.0** | Model card (page); `hexgrad/kokoro/LICENSE` (inference code, Apache-2.0) | ✅ Approved |
| Kokoro-82M Hindi voices | TTS | **Apache-2.0** | Model card (page) | ✅ Approved (quality to test) |
| Kokoro v1.0 multi-language package (`kokoro-multi-lang-v1_0`: model, 54-voice table, lexicons) as packaged by sherpa-onnx | TTS (English and Hindi voices below) | **Apache-2.0** | `LICENSE` file inside the downloaded package, read 9 Dec 2026 (Apache-2.0 text); model card (page) | ✅ Approved. Voice **training-data** provenance rests on the model card's statement; not independently audited |
| Piper `hi_IN` voice(s) | Hindi TTS | Collection licence **MIT** (page); **individual voices may have their own licence in their `MODEL_CARD`** (page) | rhasspy/piper-voices README | 🔍 **Blocked until its MODEL_CARD is read (gate before Phase 6)** |
| OpenAI Whisper models | STT (local) | **MIT** (code and weights) | `openai/whisper/LICENSE`; README (page) | ✅ Approved |
| Silero VAD | Voice activity detection | **MIT** | `snakers4/silero-vad/LICENSE` | ✅ Approved |
| Tesseract `eng` + `hin` traineddata | OCR | **Apache-2.0** | `tesseract-ocr/tessdata_fast/LICENSE` | ✅ Approved |
| Local GGUF LLM for Private mode | Offline lessons | Depends on model (e.g. Apache-2.0 for some families, custom terms for others) | — | 🔍 **Chosen in Phase 2; licence read before download** |
| Indic Parler-TTS *(future)* | Hindi TTS | **Apache-2.0** | Model card (page) | ⏸ Not used yet |
| IndicConformer *(future)* | Hindi STT | **MIT**, gated download | Model card (page) | ⏸ Not used yet |
| Surya weights | — | Modified OpenRAIL-M with revenue threshold | README (page) | ❌ Rejected (policy) |

### 5a. Voice Library (the voices PodClass can offer)

Key `kokoro-multi-lang-v1.0` = the Kokoro v1.0 package row above. Persona names are our own; the model's own speaker name is kept only as provenance. **No voice is a clone of, or named after, a real person**, and the server has no way to add a voice from a recording.

| Voice id | Persona | Language | Model speaker (id) | Licence key |
| :--- | :--- | :--- | :--- | :--- |
| `en-maya` | Maya | English | `af_heart` (3) | `kokoro-multi-lang-v1.0` |
| `en-daniel` | Daniel | English | `bm_daniel` (24) | `kokoro-multi-lang-v1.0` |
| `en-eli` | Eli | English | `am_eric` (13) | `kokoro-multi-lang-v1.0` |
| `hi-asha` | Asha | Hindi | `hf_alpha` (31) | `kokoro-multi-lang-v1.0` |
| `hi-meera` | Meera | Hindi | `hf_beta` (32) | `kokoro-multi-lang-v1.0` |
| `hi-ravi` | Ravi | Hindi | `hm_omega` (33) | `kokoro-multi-lang-v1.0` |
| `hi-kabir` | Kabir | Hindi | `hm_psi` (34) | `kokoro-multi-lang-v1.0` |

A unit test (`voice_test.cpp`) fails if a voice in the code has no row here.

Model files are **never committed** (`.gitignore` blocks `*.onnx`, `*.bin`, `*.gguf`, `*.pt`, `*.pth`, `*.safetensors`). `models/manifest.json` (Phase 2) will list each file's source URL, SHA-256 checksum and the licence row above.

## 6. Cloud Services (terms of service, not licences)

| Service | Used for | Key term (from TECHNOLOGY_COMPARISON.md) | Action |
| :--- | :--- | :--- | :--- |
| Google Gemini API, free tier | Lessons, OCR, optional TTS | Free-tier content is used to improve Google's products | Developer accepts terms when creating the key (Phase 2); in-app notice (SECURITY_AND_PRIVACY.md §8.2) |
| Groq, free plan | Fallback lessons, STT | No retention of inference data by default | Developer accepts terms when creating the key (Phase 2) |
| OpenRouter *(experiments only)* | Testing models | Depends on upstream provider | Not used with real student data |

---

## 7. The GPL-3.0 Question (espeak-ng)

> **Update (Phase 2 Task 5, 6 Dec 2026):** the sherpa-onnx v2.0.x C API marks `data_dir` (espeak-ng-data) as *"Ignored since v2.0.0"*, and the repo's Kokoro example uses `lexicon-en-us.txt` instead. Running Kokoro through it needed no espeak-ng data. The prebuilt's binary content has **not** been inspected for espeak-ng code; until it is, treat the finding below as possible, not confirmed. The Piper Hindi path (Phase 6) may still use espeak-ng.

**Finding:** Piper and Kokoro voices use **espeak-ng** to turn text into phonemes, and espeak-ng is **GPL-3.0** (confirmed from its `COPYING` file). If the sherpa-onnx build we use includes espeak-ng (to be confirmed by inspecting the build in the Phase 2 spike), then the **PodClass server binary** contains GPL-3.0 code.

**What that means in practice:**

| Situation | Obligation | PodClass |
| :--- | :--- | :--- |
| Running the server ourselves (local or hosted) | GPL-3.0 obligations are triggered by **distributing** a binary. Running a service is not distribution (that's the AGPL difference) | ✅ No extra obligation |
| Publishing server binaries or a Docker image | The combined binary must be offered under GPL-3.0 terms, with source available | ✅ Our source is already public, and MIT code can be combined into a GPL-3.0 work. We'd ship `COPYING` and a source link with any binary release |
| Web app / PWA | No espeak-ng inside | ✅ Unaffected |
| Android / iOS apps | No espeak-ng inside, because TTS runs on the server | ✅ Unaffected. ⚠️ If we ever move TTS **on-device**, the app would contain GPL code: that needs a new review, especially for the App Store |

**Rule added:** on-device TTS in the mobile apps requires a licence review first.

---

## 8. Our Obligations Checklist

- [ ] Keep every third-party copyright notice. Generate `THIRD_PARTY_NOTICES.md` from this file in Phase 10 and ship it with every release (and show it in the app's About screen).
- [ ] Include Apache-2.0 `NOTICE` files (OpenSSL, sherpa-onnx, Tesseract, TypeScript, Playwright, Ninja, Kokoro) where those components are distributed.
- [ ] Ship GPL-3.0 text and a source link with any **server binary** release that contains espeak-ng.
- [ ] Read and record the Piper Hindi voice `MODEL_CARD` before Phase 6.
- [ ] Read and record the local GGUF model licence before Phase 2 download.
- [ ] Re-run this licence check whenever a dependency is added or upgraded (part of the Definition of Done).

---

### Sources (checked 4 Dec 2026)

- Licence files: fetched from each project's official GitHub repository (`<owner>/<repo>` as listed in the tables) with a blob-filtered `git clone`, and identified from the licence text.
- Piper voices: [rhasspy/piper-voices README](https://huggingface.co/rhasspy/piper-voices/blob/main/README.md?code=true) (collection MIT; per-voice licences in MODEL_CARD), [piper-checkpoints `hi` folder](https://huggingface.co/datasets/rhasspy/piper-checkpoints/tree/main/hi)
- Model cards and service terms: see the source lists in [TECHNOLOGY_COMPARISON.md](TECHNOLOGY_COMPARISON.md) §1–§4
