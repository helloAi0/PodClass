# Changelog

All notable changes to PodClass. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Version tags start at `v0.2.0` with the Phase 2 prototype (see [PROJECT_PLAN.md](PROJECT_PLAN.md)).

## [Unreleased]

### Phase 1 — Windows 11 Development Environment & C++ Fundamentals (in progress)

#### Added
- Windows 11 setup guide (`docs/setup/windows-11.md`): winget installs, vcpkg with `VCPKG_ROOT`, Developer PowerShell, troubleshooting.
- `scripts/verify-env.ps1`: checks the whole toolchain and exits 0 or 1.

### Phase 0 — Research, Feasibility, and System Design (completed 2026-12-04)

#### Added
- Product overview (`README.md`) with Modules A–I and the end-to-end lesson flow.
- System architecture (`ARCHITECTURE.md`): components, REST + Server-Sent Events protocol design, sequence diagrams, tutor state machine, data model, lesson JSON contract, three deployment topologies, trust boundaries.
- Project plan (`PROJECT_PLAN.md`) with acceptance criteria for Phases 0–11, target metrics and a risk register.
- Technology comparison (`TECHNOLOGY_COMPARISON.md`) for LLM, TTS, STT and OCR, with verified sources.
- Tech stack (`TECH_STACK.md`): C++20/MSVC, CMake + vcpkg, cpp-httplib, nlohmann/json, SQLiteCpp, spdlog, GoogleTest; React, TypeScript, Vite, Capacitor.
- Security and privacy (`SECURITY_AND_PRIVACY.md`): STRIDE and OWASP LLM Top 10 threat model, upload rules, auth, cost limits, retention, DPDP Rules 2025 mapping.
- Licence inventory (`LICENCE_INVENTORY.md`) with 35 licences verified from source.
- Architecture Decision Records 0001–0006 (`docs/adr/`).
- Study notes and interview questions for every task (`docs/learning/`).
- Phase 0 review and sign-off (`docs/PHASE_0_REVIEW.md`).
- Baseline `.gitignore` blocking secrets, build output, model weights, databases and audio.
