# ADR 0006 — Authentication and Sessions

- **Status:** Accepted
- **Date:** 2026-12-04
- **Phase:** 0, Task 9
- **Details:** [SECURITY_AND_PRIVACY.md §6](../../SECURITY_AND_PRIVACY.md#6-authentication-sessions-and-secrets)

## Context

PodClass runs in two modes:

- **Local:** one student on their own PC, Phases 2–9.
- **Hosted:** many students, Phase 10+, used from the web, PWA, Android and iOS.

The backend is C++ with a small dependency set (ADR 0005). Adding an OpenID Connect client in C++ is significant work. The hosted audience is university students.

## Decision

1. **Local mode:** no authentication; the server binds to `127.0.0.1` only.
2. **Hosted mode:** email + password accounts.
   - Passwords hashed with **Argon2id** (libsodium).
   - Random 256-bit session tokens stored hashed on the server.
   - Web: **HttpOnly, Secure, SameSite=Lax** cookie, plus a required custom header for CSRF protection.
   - Mobile: the same token kept in platform secure storage.
3. Hosted mode is for students **18+** (self-declared) in v1. Supporting under-18 users requires a verifiable parental-consent flow (DPDP Rules) and a separate review.
4. "Sign in with Google" (OIDC) is a later option, not v1.

## Consequences

- **Positive:** Small, well-understood mechanisms; one extra dependency (libsodium); local development needs no login at all.
- **Negative:** We store password hashes and must handle resets (an email provider is needed in Phase 10). An 18+ restriction excludes school students for now.
- **Follow-up:** Phase 10 implements and tests accounts; Phase 11 runs the security checklist in SECURITY_AND_PRIVACY.md §10.
