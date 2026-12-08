import { render, screen } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it } from "vitest";
import { MemoryStore } from "../storage/memoryStore";
import { RecentLessons } from "./RecentLessons";

describe("RecentLessons", () => {
  it("shows nothing when there are no lessons", () => {
    const { container } = render(<RecentLessons store={new MemoryStore()} />);
    expect(container).toBeEmptyDOMElement();
  });

  it("lists lessons as links, with continue info, and says that notes are not kept", async () => {
    const store = new MemoryStore();
    await store.touchLesson("lsn_0123456789abcdef", "Ohm's law");
    await store.savePosition("lsn_0123456789abcdef", 2, 65);
    await store.touchLesson("lsn_fedcba9876543210", "");
    render(<RecentLessons store={store} />);
    const link = await screen.findByRole("link", { name: "Ohm's law" });
    expect(link).toHaveAttribute("href", "#/lesson/lsn_0123456789abcdef");
    expect(screen.getByText(/continue from part 3 \(1:05\)/)).toBeInTheDocument();
    expect(screen.getByRole("link", { name: "Untitled lesson" })).toBeInTheDocument();
    expect(screen.getByText(/not your notes/)).toBeInTheDocument();
  });

  it("removes a lesson from the list", async () => {
    const store = new MemoryStore();
    await store.touchLesson("lsn_0123456789abcdef", "Ohm's law");
    render(<RecentLessons store={store} />);
    await userEvent.click(await screen.findByRole("button", { name: "Remove Ohm's law from the list" }));
    expect(screen.queryByRole("link", { name: "Ohm's law" })).toBeNull();
    expect(await store.listRecent(5)).toEqual([]);
  });
});
