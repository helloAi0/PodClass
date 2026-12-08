// Fails the build if the files we ship to browsers contain anything that looks like a secret,
// a backend environment variable name, or a private address.
//
// Why: API keys live ONLY in the backend's environment. A key that reaches dist/ is public the
// moment the site is deployed. This is a safety net behind the real rule ("never put a key in
// frontend code"); it cannot prove the absence of every secret, it catches the usual mistakes.
import { readdirSync, readFileSync, statSync } from "node:fs";
import { join, extname } from "node:path";
import { fileURLToPath } from "node:url";

/** [name, regular expression] */
export const RULES = [
  ["Google API key", /AIza[0-9A-Za-z_-]{35}/],
  ["OpenAI/OpenRouter-style key", /\bsk-[A-Za-z0-9_-]{20,}/],
  ["Groq key", /\bgsk_[A-Za-z0-9]{20,}/],
  ["AWS access key id", /\bAKIA[0-9A-Z]{16}\b/],
  ["GitHub token", /\bgh[pousr]_[A-Za-z0-9]{30,}/],
  ["Slack token", /\bxox[abprs]-[A-Za-z0-9-]{10,}/],
  ["Private key block", /-----BEGIN [A-Z ]*PRIVATE KEY-----/],
  ["Backend secret variable name", /\b(GEMINI|GROQ|OPENROUTER|OPENAI|ANTHROPIC)_API_KEY\b/],
  ["Backend settings variable name", /\bPODCLASS_(LOCAL_LLM_URL|TTS_MODEL_DIR|TTS_LEXICON|DATA_DIR|BACKEND)\b/],
  ["Loopback or private address", /\b(127\.0\.0\.1|0\.0\.0\.0|192\.168\.\d{1,3}\.\d{1,3}|10\.\d{1,3}\.\d{1,3}\.\d{1,3}|172\.(1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})\b/],
  ["localhost URL", /\blocalhost:\d{2,5}/],
];

const TEXT_EXTENSIONS = new Set([".js", ".mjs", ".css", ".html", ".json", ".txt", ".svg", ".webmanifest"]);

/** @returns {Array<{file: string, rule: string, sample: string}>} */
export function scanText(file, text) {
  const findings = [];
  for (const [rule, pattern] of RULES) {
    const match = pattern.exec(text);
    if (match) {
      // Never print a whole secret into CI logs: show the first characters only.
      findings.push({ file, rule, sample: match[0].slice(0, 6) + "…" });
    }
  }
  return findings;
}

function* walk(dir) {
  for (const name of readdirSync(dir)) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) yield* walk(path);
    else yield path;
  }
}

/** @returns {{ findings: Array<{file: string, rule: string, sample: string}>, files: number }} */
export function scanDirectory(dir) {
  const findings = [];
  let files = 0;
  for (const path of walk(dir)) {
    const extension = extname(path).toLowerCase();
    if (extension === ".map") {
      findings.push({ file: path, rule: "Source map shipped (exposes original source)", sample: "" });
      continue;
    }
    if (!TEXT_EXTENSIONS.has(extension)) continue;
    files += 1;
    findings.push(...scanText(path, readFileSync(path, "utf8")));
  }
  return { findings, files };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const dir = process.argv[2] ?? "dist";
  const { findings, files } = scanDirectory(dir);
  if (findings.length > 0) {
    console.error(`Bundle check FAILED: ${findings.length} finding(s) in ${dir}`);
    for (const f of findings) console.error(`  - ${f.rule}: ${f.file} (${f.sample})`);
    process.exit(1);
  }
  console.log(`Bundle check passed: ${files} text files in ${dir} contain no key patterns, backend variable names or private addresses.`);
}
