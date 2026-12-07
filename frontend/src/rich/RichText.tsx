import katex from "katex";
import "katex/dist/katex.min.css";
import { memo, useMemo } from "react";
import { parseRichText, type RichToken } from "./parseRichText";

/** KaTeX options that matter for safety: `trust` off (no \href, \includegraphics, \url ...), bounded expansion. */
const KATEX = { throwOnError: false, trust: false, strict: "ignore", maxExpand: 1000, maxSize: 30 } as const;

function renderMath(latex: string, displayMode: boolean): string {
  try {
    return katex.renderToString(latex, { ...KATEX, displayMode });
  } catch {
    return ""; // unreachable with throwOnError:false, but a render error must never blank the page
  }
}

function Math({ latex, display }: { latex: string; display: boolean }) {
  const html = useMemo(() => renderMath(latex, display), [latex, display]);
  const Tag = display ? "div" : "span";
  // The string comes from KaTeX (trust:false), which escapes the source; it is not the raw model text.
  return <Tag className={display ? "math-block" : "math-inline"} dangerouslySetInnerHTML={{ __html: html }} />;
}

function Token({ token }: { token: RichToken }) {
  switch (token.kind) {
    case "text":
      return <>{token.text}</>;
    case "inlineMath":
      return <Math latex={token.latex} display={false} />;
    case "blockMath":
      return <Math latex={token.latex} display />;
    case "codeBlock":
      return (
        <pre className="code-block">
          <code data-language={token.language || undefined}>{token.code}</code>
        </pre>
      );
    case "inlineCode":
      return <code className="code-inline">{token.code}</code>;
  }
}

/** Shows a segment's display_text: equations as real equations, code as code, the rest as text. */
export const RichText = memo(function RichText({ text }: { text: string }) {
  const tokens = useMemo(() => parseRichText(text), [text]);
  return (
    <div className="rich-text">
      {tokens.map((token, i) => (
        <Token key={i} token={token} />
      ))}
    </div>
  );
});
