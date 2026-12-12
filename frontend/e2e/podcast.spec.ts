import AxeBuilder from "@axe-core/playwright";
import { expect, test, type Page } from "@playwright/test";

const NOTES = "A battery stores chemical energy and turns it into an electric current.";

async function startPodcast(page: Page, hosts: 2 | 3 = 3) {
  await page.goto("/");
  await page.getByRole("link", { name: "Podcast studio" }).click();
  await expect(page.getByRole("heading", { level: 1, name: "Turn your notes into a podcast" })).toBeVisible();
  await page.getByLabel("Notes for the podcast").fill(NOTES);
  await page.getByLabel("Length in minutes").fill("3");
  if (hosts === 2) await page.getByLabel(/^Two: presenter and expert/).check();
  await page.getByRole("button", { name: "Write the podcast" }).click();
  await expect(page).toHaveURL(/#\/podcast\/pod_[0-9a-f]{16}$/);
  await expect(page.getByRole("heading", { level: 1, name: "How a battery works" })).toBeVisible();
}

async function noHorizontalScroll(page: Page) {
  return page.evaluate(() => document.documentElement.scrollWidth <= document.documentElement.clientWidth);
}

test.describe("podcast studio", () => {
  test("write, edit, change a voice, voice, play, download", async ({ page }) => {
    const problems: string[] = [];
    page.on("pageerror", (e) => problems.push(String(e)));
    // The two refusals below (422 script rules, 400 shared voice) are provoked on purpose; the browser logs them.
    const expected = /status of (400|422)/;
    page.on("console", (m) => m.type() === "error" && !expected.test(m.text()) && problems.push(m.text()));

    await startPodcast(page);
    await expect(page.getByLabel("Curious student, part 2")).toBeVisible(); // three hosts
    expect((await new AxeBuilder({ page }).analyze()).violations).toEqual([]);

    // Edit what the expert says; saving is only possible after a change.
    await expect(page.getByRole("button", { name: "Save script" })).toBeDisabled();
    await page.getByLabel("Expert, part 3").fill("Two metals sit in a chemical bath, and that lets the charge move along.");
    await expect(page.getByRole("button", { name: "Voice the episode" })).toBeDisabled();
    await page.getByRole("button", { name: "Save script" }).click();
    await expect(page.getByRole("button", { name: "Save script" })).toBeDisabled();
    await expect(page.getByRole("button", { name: "Voice the episode" })).toBeEnabled();

    // A script that breaks a rule is refused with the reason, and the typed text stays.
    await page.getByLabel("Presenter, part 1").fill("See https://example.com for more on this topic.");
    await page.getByRole("button", { name: "Save script" }).click();
    await expect(page.getByRole("alert")).toContainText("markup, a link, an equation or a stage direction");
    await expect(page.getByLabel("Presenter, part 1")).toHaveValue("See https://example.com for more on this topic.");
    await page.getByRole("button", { name: "Discard changes" }).click();

    // Two hosts cannot share one voice.
    await page.getByLabel("Expert's voice").selectOption("en-maya");
    await expect(page.getByRole("alert")).toContainText(/each host needs a different voice/i);
    await expect(page.getByLabel("Expert's voice")).toHaveValue("en-daniel");
    await page.getByLabel("Curious student's voice").selectOption("en-eli"); // the voice it already has: allowed

    // Voice it: progress, then the player.
    await page.getByRole("button", { name: "Voice the episode" }).click();
    await expect(page.getByRole("status").filter({ hasText: /Voicing the episode: \d of 6 parts done/ })).toBeVisible();
    const player = page.getByLabel("Podcast episode");
    await expect(player).toBeVisible({ timeout: 20_000 });
    await expect(page.getByRole("link", { name: /Download the episode/ })).toHaveAttribute("download", "how-a-battery-works.wav");
    await expect.poll(() => player.evaluate((a: HTMLAudioElement) => a.duration)).toBeGreaterThan(9);

    // Play from the expert's part: the player jumps there and that turn is marked.
    await page.getByRole("button", { name: "Play from Expert, part 3" }).click();
    await expect.poll(() => player.evaluate((a: HTMLAudioElement) => a.currentTime)).toBeGreaterThanOrEqual(3.8);
    await expect(page.getByLabel("Expert, part 3").locator("xpath=ancestor::li")).toHaveAttribute("aria-current", "true");
    expect((await new AxeBuilder({ page }).analyze()).violations).toEqual([]);

    // The downloaded file is a real WAV of the stated length.
    const href = await page.getByRole("link", { name: /Download the episode/ }).getAttribute("href");
    const bytes = await page.evaluate(async (url) => new Uint8Array(await (await fetch(url!)).arrayBuffer()).slice(0, 12), href);
    expect(String.fromCharCode(...bytes.slice(0, 4))).toBe("RIFF");
    expect(String.fromCharCode(...bytes.slice(8, 12))).toBe("WAVE");

    // Editing one turn after voicing: the episode must be voiced again (only that part).
    await page.getByLabel("Curious student, part 2").fill("I always wondered what is really inside one of those.");
    await page.getByRole("button", { name: "Save script" }).click();
    await expect(page.getByLabel("Podcast episode")).toHaveCount(0);
    await expect(page.getByText("Only the parts you changed will be voiced again.")).toBeVisible();
    await expect(page.getByRole("button", { name: "Voice the episode" })).toBeEnabled();

    expect(problems).toEqual([]);
  });

  test("a two-host episode, listed under your podcasts, can be deleted", async ({ page }) => {
    await startPodcast(page, 2);
    await expect(page.getByLabel("Curious student, part 2")).toHaveCount(0);
    await expect(page.getByLabel("Presenter, part 1")).toBeVisible();
    await page.getByRole("link", { name: "New podcast" }).click();
    await expect(page.getByRole("link", { name: "How a battery works" }).first()).toBeVisible();
    await page.getByRole("link", { name: "How a battery works" }).first().click();
    await page.getByRole("button", { name: "Delete this podcast" }).click();
    await expect(page).toHaveURL(/#\/podcast$/);
    await expect(page.getByRole("heading", { level: 1, name: "Turn your notes into a podcast" })).toBeVisible();
  });

  test("works on a phone-sized screen without sideways scrolling", async ({ page }) => {
    await page.setViewportSize({ width: 360, height: 740 });
    await startPodcast(page);
    expect(await noHorizontalScroll(page)).toBe(true);
    expect((await new AxeBuilder({ page }).analyze()).violations).toEqual([]);
  });

  test("an unknown podcast says so", async ({ page }) => {
    await page.goto("/#/podcast/pod_0000000000000000");
    await expect(page.getByRole("heading", { name: "Podcast not found" })).toBeVisible();
  });
});
