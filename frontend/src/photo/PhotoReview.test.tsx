import { render, screen } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it, vi } from "vitest";
import type { OcrBlock } from "../api/types";
import { PhotoReview, composeNotes } from "./PhotoReview";

const sure: OcrBlock = { kind: "text", text: "Newton's second law", confidence: 0.97, needs_review: false };
const shaky: OcrBlock = { kind: "text", text: "Force equals mass tines acceleration", confidence: 0.5, needs_review: true };
const equation: OcrBlock = { kind: "math", text: "F = m a", confidence: 1, needs_review: true };

function setup(blocks: OcrBlock[]) {
  const onUse = vi.fn();
  const onCancel = vi.fn();
  render(<PhotoReview photoUrl="/api/v1/images/img_0123456789abcdef" blocks={blocks} onUse={onUse} onCancel={onCancel} />);
  return { onUse, onCancel };
}

describe("composeNotes", () => {
  it("wraps equations in $$ and separates parts with a blank line", () => {
    expect(
      composeNotes([
        { kind: "text", text: " Ohm ", removed: false },
        { kind: "math", text: "V = I R", removed: false },
        { kind: "math", text: "$$x$$", removed: false },
        { kind: "text", text: "gone", removed: true },
        { kind: "text", text: "   ", removed: false },
      ]),
    ).toBe("Ohm\n\n$$V = I R$$\n\n$$x$$");
  });
});

describe("PhotoReview", () => {
  it("lets confident text through at once", async () => {
    const { onUse } = setup([sure]);
    expect(screen.getByRole("status")).toHaveTextContent("Everything is checked");
    await userEvent.click(screen.getByRole("button", { name: "Use this text" }));
    expect(onUse).toHaveBeenCalledWith("Newton's second law");
  });

  it("will not use the text until every highlighted part is checked or edited", async () => {
    const { onUse } = setup([sure, shaky, equation]);
    const use = screen.getByRole("button", { name: "Use this text" });
    expect(use).toBeDisabled();
    expect(screen.getByText("2 parts still to check.")).toBeInTheDocument();
    expect(screen.getByText(/The reader was not sure/)).toBeInTheDocument();
    expect(screen.getByText(/An equation/)).toBeInTheDocument();

    await userEvent.click(screen.getByLabelText("I checked part 3 (equation)"));
    expect(use).toBeDisabled();
    // Fixing the typo counts as checking it.
    const box = screen.getByLabelText("Part 2");
    await userEvent.clear(box);
    await userEvent.type(box, "Force equals mass times acceleration");
    expect(use).toBeEnabled();
    await userEvent.click(use);
    expect(onUse).toHaveBeenCalledWith("Newton's second law\n\nForce equals mass times acceleration\n\n$$F = m a$$");
  });

  it("removing a flagged part removes the need to check it, and can be undone", async () => {
    setup([sure, shaky]);
    const use = screen.getByRole("button", { name: "Use this text" });
    expect(use).toBeDisabled();
    await userEvent.click(screen.getByRole("button", { name: "Remove part 2" }));
    expect(use).toBeEnabled();
    await userEvent.click(screen.getByRole("button", { name: "Undo" }));
    expect(use).toBeDisabled();
  });

  it("explains an empty reading and offers no text to use", () => {
    setup([]);
    expect(screen.getByRole("status")).toHaveTextContent("No readable text");
    expect(screen.getByRole("button", { name: "Use this text" })).toBeDisabled();
  });

  it("discarding calls back", async () => {
    const { onCancel } = setup([sure]);
    await userEvent.click(screen.getByRole("button", { name: "Discard photo" }));
    expect(onCancel).toHaveBeenCalled();
  });

  it("shows the photo from the address it was given", () => {
    setup([sure]);
    expect(screen.getByAltText("The photo you took")).toHaveAttribute("src", "/api/v1/images/img_0123456789abcdef");
  });
});
