/// <reference types="vitest/config" />
import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";

// In development the browser talks to Vite (same origin) and Vite forwards /api to the
// C++ backend. The backend address is a development detail; nothing about it (and no key)
// is compiled into the bundle. See API_SPECIFICATION.md.
export default defineConfig({
  plugins: [react()],
  server: {
    port: 5173,
    proxy: {
      "/api": { target: process.env["PODCLASS_BACKEND"] ?? "http://127.0.0.1:8080", changeOrigin: false },
    },
  },
  // `vite preview` serves the production build (used by the end-to-end test) and forwards /api too.
  preview: {
    port: 4173,
    proxy: {
      "/api": { target: process.env["PODCLASS_BACKEND"] ?? "http://127.0.0.1:8080", changeOrigin: false },
    },
  },
  test: {
    environment: "jsdom",
    globals: true,
    setupFiles: ["./src/test/setup.ts"],
    include: ["src/**/*.test.{ts,tsx}", "scripts/**/*.test.ts"],
  },
});
