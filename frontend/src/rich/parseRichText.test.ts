import { describe, expect, it } from "vitest";
import { parseRichText } from "./parseRichText";

describe("parseRichText", () => {
  it("returns plain text as one token", () => {
    expect(parseRichText("Ohm's law")).toEqual([{ kind: "text", text: "Ohm's law" }]);
    expect(parseRichText("")).toEqual([]);
  });

  it("finds display math", () => {
    expect(parseRichText("So $$V = I R$$ holds.")).toEqual([
      { kind: "text", text: "So " },
      { kind: "blockMath", latex: "V = I R" },
      { kind: "text", text: " holds." },
    ]);
    expect(parseRichText("\\[x^2\\]")).toEqual([{ kind: "blockMath", latex: "x^2" }]);
  });

  it("finds inline math in both styles", () => {
    expect(parseRichText("where $x$ is small and \\(y\\) is large")).toEqual([
      { kind: "text", text: "where " },
      { kind: "inlineMath", latex: "x" },
      { kind: "text", text: " is small and " },
      { kind: "inlineMath", latex: "y" },
      { kind: "text", text: " is large" },
    ]);
  });

  it("does not mistake prices for math", () => {
    expect(parseRichText("It costs $5 and $6 today")).toEqual([{ kind: "text", text: "It costs $5 and $6 today" }]);
    expect(parseRichText("a $ b $ c")).toEqual([{ kind: "text", text: "a $ b $ c" }]);
  });

  it("finds code blocks with and without a language, and keeps $ inside code as code", () => {
    expect(parseRichText("```python\nx = '$$'\nprint(x)\n```")).toEqual([
      { kind: "codeBlock", language: "python", code: "x = '$$'\nprint(x)" },
    ]);
    expect(parseRichText("```\nplain\n```")).toEqual([{ kind: "codeBlock", language: "", code: "plain" }]);
  });

  it("finds inline code", () => {
    expect(parseRichText("call `f(x)` now")).toEqual([
      { kind: "text", text: "call " },
      { kind: "inlineCode", code: "f(x)" },
      { kind: "text", text: " now" },
    ]);
  });

  it("leaves unclosed delimiters as text", () => {
    for (const text of ["$$V = I R", "```python\nx = 1", "an unclosed `tick", "\\(x", "price $"]) {
      expect(parseRichText(text)).toEqual([{ kind: "text", text }]);
    }
  });

  it("keeps HTML as text (it is escaped later by React, never parsed)", () => {
    expect(parseRichText("<script>alert(1)</script>")).toEqual([
      { kind: "text", text: "<script>alert(1)</script>" },
    ]);
  });

  it("handles several mixed parts in order", () => {
    const kinds = parseRichText("Let $a$ and $$b$$ then ```js\nc\n``` ok").map((t) => t.kind);
    expect(kinds).toEqual(["text", "inlineMath", "text", "blockMath", "text", "codeBlock", "text"]);
  });
});
