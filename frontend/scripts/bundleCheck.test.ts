// @ts-expect-error plain .mjs without type declarations
import { scanDirectory, scanText } from "./bundleCheck.mjs";
import { mkdtempSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, describe, expect, it } from "vitest";

type Finding = { file: string; rule: string; sample: string };
const rules = (text: string): string[] => (scanText("x.js", text) as Finding[]).map((f) => f.rule);

describe("bundle check rules", () => {
  it("flags typical keys (fake ones built at run time, so this file is not itself a finding)", () => {
    expect(rules("AIza" + "x".repeat(35))).toContain("Google API key");
    expect(rules("const k='sk-" + "a1".repeat(15) + "'")).toContain("OpenAI/OpenRouter-style key");
    expect(rules("gsk_" + "A".repeat(30))).toContain("Groq key");
    expect(rules("AKIA" + "A".repeat(16))).toContain("AWS access key id");
    expect(rules("ghp_" + "a".repeat(36))).toContain("GitHub token");
    expect(rules("-----BEGIN " + "RSA PRIVATE KEY-----")).toContain("Private key block");
  });

  it("flags backend variable names and private addresses", () => {
    expect(rules("process.env.GEMINI_API_KEY")).toContain("Backend secret variable name");
    expect(rules("PODCLASS_LOCAL_LLM_URL")).toContain("Backend settings variable name");
    expect(rules('fetch("http://127.0.0.1:8080/api")')).toContain("Loopback or private address");
    expect(rules("http://192.168.1.20/x")).toContain("Loopback or private address");
    expect(rules("http://10.0.0.5/x")).toContain("Loopback or private address");
    expect(rules("http://localhost:3000")).toContain("localhost URL");
  });

  it("accepts ordinary code and text, including look-alikes", () => {
    expect(rules("const sk = 5; task-list; ask-me-anything; 1.10.100")).toEqual([]);
    expect(rules("/api/v1/lessons and /api/v1/audio/abc.wav")).toEqual([]);
    expect(rules("version 10.2.3 and 192.1.1")).toEqual([]);
  });

  it("never prints a whole secret", () => {
    const [finding] = scanText("x.js", "AIza" + "S".repeat(35)) as Finding[];
    expect(finding?.sample).toBe("AIzaSS…");
  });
});

describe("scanDirectory", () => {
  const dirs: string[] = [];
  afterEach(() => {
    for (const d of dirs.splice(0)) rmSync(d, { recursive: true, force: true });
  });
  const make = (files: Record<string, string>) => {
    const dir = mkdtempSync(join(tmpdir(), "bundle-"));
    dirs.push(dir);
    for (const [name, content] of Object.entries(files)) {
      mkdirSync(join(dir, name, ".."), { recursive: true });
      writeFileSync(join(dir, name), content);
    }
    return dir;
  };

  it("passes a clean build", () => {
    const dir = make({ "index.html": "<html></html>", "assets/app.js": "console.log(1)", "assets/f.woff2": "binary AIza" });
    expect(scanDirectory(dir)).toEqual({ findings: [], files: 2 }); // binary fonts are not scanned
  });

  it("finds a secret in a nested file and a shipped source map", () => {
    const dir = make({ "assets/app.js": "x='gsk_" + "b".repeat(30) + "'", "assets/app.js.map": "{}" });
    const { findings } = scanDirectory(dir) as { findings: Finding[] };
    expect(findings.map((f) => f.rule)).toEqual(expect.arrayContaining(["Groq key", "Source map shipped (exposes original source)"]));
  });
});
