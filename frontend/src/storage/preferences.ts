import type { Language, Level } from "../api/types";

/** What the student chose last time on the input form. A per-browser convenience, never required. */
export interface Preferences {
  language: Language;
  level: Level;
  /** A voice id, or "" for the language's default. Checked against the server's list before use. */
  voice: string;
}

export const DEFAULT_PREFERENCES: Preferences = { language: "en", level: "undergraduate", voice: "" };

const KEY = "podclass.preferences.v1";
const LANGUAGES: readonly string[] = ["en", "hi", "hinglish"];
const LEVELS: readonly string[] = ["school", "undergraduate", "postgraduate"];

/** Reads saved choices; anything missing, damaged or unexpected falls back to the defaults. */
export function loadPreferences(storage: Pick<Storage, "getItem"> | null = safeStorage()): Preferences {
  try {
    const raw = storage?.getItem(KEY);
    if (raw === null || raw === undefined) return DEFAULT_PREFERENCES;
    const value: unknown = JSON.parse(raw);
    if (typeof value !== "object" || value === null) return DEFAULT_PREFERENCES;
    const { language, level, voice } = value as Record<string, unknown>;
    return {
      language: typeof language === "string" && LANGUAGES.includes(language) ? (language as Language) : DEFAULT_PREFERENCES.language,
      level: typeof level === "string" && LEVELS.includes(level) ? (level as Level) : DEFAULT_PREFERENCES.level,
      voice: typeof voice === "string" && /^[a-z-]{1,40}$/.test(voice) ? voice : "",
    };
  } catch {
    return DEFAULT_PREFERENCES;
  }
}

export function savePreferences(preferences: Preferences, storage: Pick<Storage, "setItem"> | null = safeStorage()): void {
  try {
    storage?.setItem(KEY, JSON.stringify(preferences));
  } catch {
    // private window, full quota, blocked storage: the form simply forgets next time
  }
}

function safeStorage(): Storage | null {
  try {
    return typeof localStorage === "undefined" ? null : localStorage;
  } catch {
    return null;
  }
}
