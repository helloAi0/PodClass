import { render } from "@testing-library/react";
import { describe, expect, it } from "vitest";
import { RichText } from "./RichText";

describe("RichText", () => {
  it("renders an equation visually (KaTeX markup), not as dollar signs", () => {
    const { container } = render(<RichText text="Ohm: $$V = I R$$" />);
    expect(container.querySelector(".math-block .katex")).not.toBeNull();
    expect(container.textContent).not.toContain("$$");
    expect(container.querySelector("annotation")?.textContent).toBe("V = I R"); // accessible MathML source
  });

  it("renders inline math inside a sentence", () => {
    const { container } = render(<RichText text="where $x$ is small" />);
    expect(container.querySelector(".math-inline .katex")).not.toBeNull();
    expect(container.textContent).toContain("where ");
    expect(container.textContent).toContain(" is small");
  });

  it("renders code as code, untouched", () => {
    const { container } = render(<RichText text={"```python\nprint('$$x$$')\n```"} />);
    expect(container.querySelector("pre code")?.textContent).toBe("print('$$x$$')");
    expect(container.querySelector(".katex")).toBeNull();
  });

  it("never turns text into HTML elements", () => {
    const { container } = render(<RichText text={'<img src=x onerror="alert(1)"><script>alert(1)</script>'} />);
    expect(container.querySelector("img")).toBeNull();
    expect(container.querySelector("script")).toBeNull();
    expect(container.textContent).toContain("<script>alert(1)</script>");
  });

  it("does not let LaTeX smuggle in links or HTML (trust is off)", () => {
    const { container } = render(
      <RichText text={"$$\\href{javascript:alert(1)}{click}\\includegraphics{http://evil/x.png}\\htmlClass{a}{b}$$"} />,
    );
    expect(container.querySelector("a")).toBeNull();
    expect(container.querySelector("img")).toBeNull();
    expect(container.querySelector("[class='a']")).toBeNull();
  });

  it("survives broken LaTeX without throwing", () => {
    const { container } = render(<RichText text="$$\\frac{1}{$$ and $$\\undefinedcommand$$" />);
    expect(container.textContent?.length).toBeGreaterThan(0);
  });
});
