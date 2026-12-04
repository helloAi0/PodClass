# ADR 0005 — C++ HTTP Library

- **Status:** Accepted
- **Date:** 2026-12-04
- **Phase:** 0, Task 8
- **Details:** [TECH_STACK.md §2.1](../../TECH_STACK.md#21-choosing-the-http-library-the-most-important-choice)

## Context

The backend must serve REST, stream Server-Sent Events, serve audio with `Range`, and make HTTPS calls to Gemini and Groq. It must build with MSVC through vcpkg and be understandable by a developer learning modern C++. Candidates checked on 4 Dec 2026:

- **cpp-httplib** v0.69.0: single header, with official SSE and LLM-streaming guides
- **Drogon** v1.9.14: async framework
- **Crow** v1.3.3
- **Boost.Beast**: part of Boost 1.92

## Decision

Use **cpp-httplib** for both the HTTP server (REST + SSE) and the outbound HTTPS client, with OpenSSL. Only `backend/src/transport/` and the provider adapters may include `httplib.h`. The worker thread pool is sized explicitly.

## Consequences

- **Positive:** One small dependency covers serving and calling. Official examples match our SSE + LLM use case. Code is easy to read and debug.
- **Negative:** Blocking I/O, so each open SSE connection holds a worker thread. Concurrency is bounded by pool size, which is fine for personal or classroom scale but not thousands of users.
- **Exit path:** Because transport is isolated, switching to Drogon (async) only touches `transport/` and the HTTP client inside the provider adapters.
