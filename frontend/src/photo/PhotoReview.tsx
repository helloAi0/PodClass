import { useId, useState } from "react";
import type { OcrBlock } from "../api/types";

interface Row {
  key: number;
  kind: OcrBlock["kind"];
  text: string;
  flagged: boolean;
  confidence: number;
  /** Checked or edited by the student. Unflagged blocks start confirmed. */
  confirmed: boolean;
  removed: boolean;
}

/** Equations are written the way the lesson page expects them; everything else is plain text. */
export function composeNotes(rows: ReadonlyArray<Pick<Row, "kind" | "text" | "removed">>): string {
  return rows
    .filter((r) => !r.removed && r.text.trim() !== "")
    .map((r) => (r.kind === "math" ? `$$${r.text.trim().replace(/^\$+|\$+$/g, "")}$$` : r.text.trim()))
    .join("\n\n");
}

function reason(row: Row): string {
  if (row.kind === "math") return "An equation: please check every symbol.";
  if (row.confidence < 0.75) return "The reader was not sure about this part.";
  return "The reader marked this part as uncertain.";
}

export interface PhotoReviewProps {
  photoUrl: string | null;
  blocks: ReadonlyArray<OcrBlock>;
  onUse: (text: string) => void;
  onCancel: () => void;
}

/** The student checks what was read. Nothing is taught until every highlighted block is checked or edited. */
export function PhotoReview({ photoUrl, blocks, onUse, onCancel }: PhotoReviewProps) {
  const [rows, setRows] = useState<Row[]>(() =>
    blocks.map((b, i) => ({
      key: i,
      kind: b.kind,
      text: b.text,
      flagged: b.needs_review,
      confidence: b.confidence,
      confirmed: !b.needs_review,
      removed: false,
    })),
  );
  const heading = useId();
  const live = rows.filter((r) => !r.removed);
  const waiting = live.filter((r) => r.flagged && !r.confirmed).length;
  const update = (key: number, patch: Partial<Row>) => setRows((all) => all.map((r) => (r.key === key ? { ...r, ...patch } : r)));
  const text = composeNotes(rows);

  return (
    <section className="photo-review" aria-labelledby={heading}>
      <h2 id={heading}>Check the text from your photo</h2>
      {rows.length === 0 ? (
        <p role="status">No readable text was found in this photo. Try a clearer, well-lit picture, or type your notes instead.</p>
      ) : (
        <>
          <p className="muted">
            This text was read by a computer and can contain mistakes. Highlighted parts need your check before they are used.
          </p>
          <p role="status" aria-live="polite">
            {waiting === 0 ? "Everything is checked." : `${waiting} part${waiting === 1 ? "" : "s"} still to check.`}
          </p>
        </>
      )}
      <div className="photo-review-body">
        {photoUrl !== null && <img className="photo-thumb" src={photoUrl} alt="The photo you took" />}
        <ol className="photo-blocks">
          {rows.map((row, index) => {
            const label = `Part ${index + 1}${row.kind === "math" ? " (equation)" : ""}`;
            if (row.removed) {
              return (
                <li key={row.key} className="photo-block removed">
                  <span>{label} removed.</span>{" "}
                  <button type="button" className="link-button" onClick={() => update(row.key, { removed: false })}>
                    Undo
                  </button>
                </li>
              );
            }
            const needsCheck = row.flagged && !row.confirmed;
            return (
              <li key={row.key} className={`photo-block${row.flagged ? " flagged" : ""}${needsCheck ? " unchecked" : ""}`}>
                <label htmlFor={`${heading}-t${row.key}`}>{label}</label>
                {row.flagged && <p className="muted">{reason(row)}</p>}
                <textarea
                  id={`${heading}-t${row.key}`}
                  value={row.text}
                  rows={Math.min(8, Math.max(2, row.text.split("\n").length + 1))}
                  className={row.kind === "math" ? "math-input" : undefined}
                  onChange={(e) => update(row.key, { text: e.target.value, confirmed: true })}
                />
                <div className="photo-block-actions">
                  {row.flagged && (
                    <label className="check">
                      <input type="checkbox" checked={row.confirmed} onChange={(e) => update(row.key, { confirmed: e.target.checked })} />I checked {label.toLowerCase()}
                    </label>
                  )}
                  <button type="button" className="link-button" onClick={() => update(row.key, { removed: true })} aria-label={`Remove ${label.toLowerCase()}`}>
                    Remove
                  </button>
                </div>
              </li>
            );
          })}
        </ol>
      </div>
      <div className="photo-review-actions">
        <button type="button" className="primary" onClick={() => onUse(text)} disabled={waiting > 0 || text === ""}>
          Use this text
        </button>
        <button type="button" className="secondary" onClick={onCancel}>
          Discard photo
        </button>
      </div>
    </section>
  );
}
