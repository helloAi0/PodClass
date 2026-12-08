# End-to-end tests (Playwright, real Chromium)

```powershell
cd frontend
npm ci
npx playwright install chromium     # once
npm run build                       # the test serves the production build with `vite preview`
npm run test:e2e                    # starts the mock backend and the preview server itself
```

`e2e/mock-backend.mjs` implements the API of `API_SPECIFICATION.md` (create, SSE events, audio with
`Range`) so the test needs no C++ build. To test against the REAL backend instead:

```powershell
# terminal 1: the real server       .\build\dev\podclass_server.exe --port 8080
# terminal 2: the web app           $env:PODCLASS_BACKEND="http://127.0.0.1:8080"; npm run dev
# terminal 3:                       $env:E2E_BASE_URL="http://localhost:5173"; npm run test:e2e
```

(The real server needs an LLM key or a local model; parts then take as long as the model takes, and the
"2 s per part" timing used by the mock is not guaranteed.)
