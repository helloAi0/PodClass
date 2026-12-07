/**
 * Splits a segment's `display_text` into plain text, math and code.
 *
 * Only these are recognised (the lesson prompt asks the model for exactly these):
 *   $$ ... $$   \[ ... \]      display math
 *   \( ... \)   $ ... $        inline math ($ needs no space inside, and no digit after the
 *                              closing $, so "it costs $5 and $6" stays text)
 *   ```lang ... ```            code block
 *   `...`                      inline code
 * Nothing is ever interpreted as HTML: the result is a list of tokens that React renders.
 * An opening delimiter without its closing partner simply stays text.
 */
export type RichToken =
  | { kind: "text"; text: string }
  | { kind: "inlineMath"; latex: string }
  | { kind: "blockMath"; latex: string }
  | { kind: "codeBlock"; code: string; language: string }
  | { kind: "inlineCode"; code: string };

const PATTERN = new RegExp(
  [
    "```([A-Za-z0-9_+-]*)[ \\t]*\\n?([\\s\\S]*?)```", // 1 language, 2 code
    "\\$\\$([\\s\\S]+?)\\$\\$", // 3
    "\\\\\\[([\\s\\S]+?)\\\\\\]", // 4
    "\\\\\\(([\\s\\S]+?)\\\\\\)", // 5
    "`([^`\\n]+)`", // 6
    "\\$(?!\\s)([^$\\n]*?[^\\s$\\\\])\\$(?!\\d)", // 7
  ].join("|"),
  "g",
);

export function parseRichText(input: string): RichToken[] {
  const tokens: RichToken[] = [];
  let last = 0;
  const pushText = (end: number) => {
    if (end > last) tokens.push({ kind: "text", text: input.slice(last, end) });
  };
  for (const match of input.matchAll(PATTERN)) {
    const start = match.index ?? 0;
    pushText(start);
    last = start + match[0].length;
    if (match[2] !== undefined) {
      tokens.push({ kind: "codeBlock", language: match[1] ?? "", code: match[2].replace(/\n$/, "") });
    } else if (match[3] !== undefined) {
      tokens.push({ kind: "blockMath", latex: match[3].trim() });
    } else if (match[4] !== undefined) {
      tokens.push({ kind: "blockMath", latex: match[4].trim() });
    } else if (match[5] !== undefined) {
      tokens.push({ kind: "inlineMath", latex: match[5].trim() });
    } else if (match[6] !== undefined) {
      tokens.push({ kind: "inlineCode", code: match[6] });
    } else if (match[7] !== undefined) {
      tokens.push({ kind: "inlineMath", latex: match[7] });
    }
  }
  pushText(input.length);
  return tokens;
}
