import { defineConfig, devices } from "@playwright/test";

/**
 * Two ways to run (see e2e/README.md):
 *  - default (CI): start the mock backend + `vite preview` of the production build;
 *  - E2E_BASE_URL=http://localhost:5173 : test an already running app (for example Vite in front of the REAL C++ backend).
 */
const external = process.env["E2E_BASE_URL"];
const MOCK_PORT = 18181;
const APP_PORT = 4173;

export default defineConfig({
  testDir: "e2e",
  timeout: 60_000,
  expect: { timeout: 10_000 },
  fullyParallel: false,
  retries: process.env["CI"] ? 1 : 0,
  reporter: process.env["CI"] ? [["list"], ["html", { open: "never" }]] : "list",
  use: {
    baseURL: external ?? `http://127.0.0.1:${APP_PORT}`,
    // A fake microphone (a steady beep) so the recording path can run without hardware or a permission prompt.
    launchOptions: { args: ["--mute-audio", "--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream"] },
    permissions: ["microphone"],
    trace: "retain-on-failure",
  },
  projects: [{ name: "chromium", use: { ...devices["Desktop Chrome"] } }],
  ...(external
    ? {}
    : {
        webServer: [
          { command: "node e2e/mock-backend.mjs", url: `http://127.0.0.1:${MOCK_PORT}/api/v1/health`, reuseExistingServer: !process.env["CI"] },
          {
            command: `npx vite preview --host 127.0.0.1 --port ${APP_PORT} --strictPort`,
            url: `http://127.0.0.1:${APP_PORT}`,
            env: { PODCLASS_BACKEND: `http://127.0.0.1:${MOCK_PORT}` },
            reuseExistingServer: !process.env["CI"],
          },
        ],
      }),
});
