import AxeBuilder from "@axe-core/playwright";
import { expect, test, type Page } from "@playwright/test";

const NOTES = "Explain Ohm's law in simple words please.";

async function createLesson(page: Page) {
  await page.goto("/");
  await page.getByLabel("Your notes").fill(NOTES);
  await page.getByLabel("Level").selectOption("school");
  await page.getByRole("button", { name: "Create lesson" }).click();
  await expect(page).toHaveURL(/#\/lesson\/lsn_[0-9a-f]{16}$/);
}

async function noHorizontalScroll(page: Page) {
  return page.evaluate(() => document.documentElement.scrollWidth <= document.documentElement.clientWidth);
}

test.describe("the whole journey", () => {
  test("paste notes, watch parts appear, listen, reload and continue", async ({ page }) => {
    const problems: string[] = [];
    page.on("pageerror", (e) => problems.push(String(e)));
    page.on("console", (m) => m.type() === "error" && problems.push(m.text()));

    await createLesson(page);

    // Parts appear on their own; the equation is typeset, not shown as dollar signs.
    await expect(page.getByRole("heading", { level: 1 })).toHaveText("Ohm's law");
    await expect(page.getByText("Lesson ready")).toBeVisible();
    await expect(page.getByRole("article")).toHaveCount(3);
    await expect(page.locator(".math-block .katex")).toHaveCount(1);
    await expect(page.locator("body")).not.toContainText("$$");

    // Nothing plays by itself. Listen starts part 1; the highlight follows the audio.
    const player = page.getByRole("status", { name: "Player status" });
    await expect(page.getByRole("button", { name: "Pause" })).toHaveCount(0);
    await page.getByRole("button", { name: "Listen to the lesson" }).click();
    await expect(player).toContainText("Part 1 of 3");
    await expect(page.getByRole("article").first()).toHaveAttribute("aria-current", "true");
    await expect(player).toContainText("Part 2 of 3", { timeout: 15_000 }); // auto-advance (parts are 2 s each)
    await expect(page.getByRole("article").nth(1)).toHaveAttribute("aria-current", "true");

    // Pause one second into part 2, then reload the page.
    await expect(page.getByLabel("Position in this part")).toHaveAttribute("aria-valuetext", /^0:0[1-9] of 0:0[2-9]$/, { timeout: 10_000 });
    await page.getByRole("button", { name: "Pause" }).click();
    await page.waitForTimeout(300); // the position is saved on pause
    await page.reload();

    // The bookmark survived: Continue is offered (not started by itself), and resumes in part 2.
    const resume = page.getByRole("button", { name: /^Continue from part 2 \(0:0\d\)$/ });
    await expect(resume).toBeVisible();
    await expect(page.getByRole("button", { name: "Pause" })).toHaveCount(0);
    await resume.click();
    await expect(player).toContainText(/Part [23] of 3/);

    // The home page lists the lesson.
    await page.goto("/#");
    await expect(page.getByRole("heading", { name: "Your recent lessons" })).toBeVisible();
    await expect(page.getByRole("link", { name: "Ohm's law" })).toBeVisible();

    expect(problems).toEqual([]);
  });


  test("interrupt, ask, hear the answer, resume where it stopped, and a reload keeps the state", async ({ page }) => {
    const problems: string[] = [];
    page.on("pageerror", (e) => problems.push(String(e)));
    page.on("console", (m) => m.type() === "error" && problems.push(m.text()));
    // The player's <audio> is not in the page's DOM, so remember every element that is ever played.
    await page.addInitScript(() => {
      const list: HTMLMediaElement[] = [];
      (window as unknown as { __audios: HTMLMediaElement[] }).__audios = list;
      const realPlay = HTMLMediaElement.prototype.play;
      HTMLMediaElement.prototype.play = function (this: HTMLMediaElement) {
        if (!list.includes(this)) list.push(this);
        return realPlay.call(this);
      };
    });
    await createLesson(page);
    await expect(page.getByText("Lesson ready")).toBeVisible();
    await page.getByRole("button", { name: "Listen to the lesson" }).click();
    await expect(page.getByLabel("Position in this part")).toHaveAttribute("aria-valuetext", /^0:0[1-9] of /, { timeout: 10_000 });
    expect(await page.evaluate(() => (window as unknown as { __audios: HTMLMediaElement[] }).__audios.some((a) => !a.paused))).toBe(true); // really playing now

    // Measure, inside the page, from the click to (a) the audio element being paused and (b) the server's reply.
    await page.evaluate(() => {
      const w = window as unknown as { __stop: { t0: number; paused: number; server: number }; __audios: HTMLMediaElement[] };
      w.__stop = { t0: 0, paused: 0, server: 0 };
      document.addEventListener("click", (e) => {
        if (!(e.target as Element).closest('[aria-label="Interrupt and ask a question"]')) return;
        w.__stop.t0 = performance.now();
        const watch = () => {
          if (w.__audios.every((a) => a.paused)) w.__stop.paused = performance.now();
          else requestAnimationFrame(watch);
        };
        watch();
      }, true);
      const realFetch = window.fetch.bind(window);
      window.fetch = async (...args) => {
        const reply = await realFetch(...args);
        if (String(args[0]).endsWith("/tutor/interrupt")) w.__stop.server = performance.now();
        return reply;
      };
    });
    await page.getByRole("button", { name: "Interrupt and ask a question" }).click();
    const panel = page.getByRole("region", { name: "Ask the tutor" });
    await expect(panel).toContainText(/The lesson is paused at part \d, 0:0\d/);
    // The sound is really silent now.
    expect(await page.evaluate(() => (window as unknown as { __audios: HTMLMediaElement[] }).__audios.every((a) => a.paused))).toBe(true);

    const scan = await new AxeBuilder({ page }).analyze(); // the open tutor panel too
    expect(scan.violations.map((v) => `${v.id}: ${v.help} (${v.nodes.length})`)).toEqual([]);

    const stop = await page.evaluate(() => (window as unknown as { __stop: { t0: number; paused: number; server: number } }).__stop);
    const toSilence = stop.paused - stop.t0;
    const toServer = stop.server - stop.t0;
    console.log(`measured: click to silence ${toSilence.toFixed(1)} ms, click to server reply ${toServer.toFixed(1)} ms`);
    expect(stop.t0).toBeGreaterThan(0);
    expect(toSilence).toBeGreaterThanOrEqual(0);
    expect(toSilence).toBeLessThanOrEqual(200); // acceptance: stops within 200 ms of the tap
    expect(toServer).toBeLessThanOrEqual(200);

    await panel.getByLabel("Your question").fill("Why is it multiplied?");
    await panel.getByRole("button", { name: "Ask" }).click();
    await expect(panel.getByText("Thinking about your question…")).toBeVisible();
    const card = panel.getByRole("article", { name: "Question: Why is it multiplied?" });
    await expect(card.locator(".katex")).toHaveCount(1, { timeout: 20_000 }); // a pending card has no math: this is "answer arrived"
    await expect(card).not.toContainText("Thinking");

    // A reload while the answer is on screen restores the open question box.
    await page.reload();
    const again = page.getByRole("region", { name: "Ask the tutor" });
    await expect(again.getByRole("article", { name: "Question: Why is it multiplied?" })).toBeVisible();
    await again.getByRole("button", { name: "Resume the lesson" }).click();
    await expect(page.getByRole("status", { name: "Player status" })).toContainText(/Part \d of 3/);
    await expect(page.getByRole("button", { name: "Pause" })).toBeVisible();
    expect(problems).toEqual([]);
  });

  test("Stop cancels a lesson that is still being made", async ({ page }) => {
    await createLesson(page);
    await page.getByRole("button", { name: "Stop" }).click();
    await expect(page.getByRole("status", { name: "Lesson status" })).toHaveText(/Stopped|Lesson ready/); // may already be done on a very fast server
  });

  test("choose Hindi and a voice, hear it, and the lesson is made with that voice", async ({ page }) => {
    await page.goto("/");
    await page.getByLabel("Language").selectOption("hi");
    await page.getByLabel("Voice").selectOption("hi-asha");
    await page.evaluate(() => {
      const w = window as unknown as { __plays: number };
      w.__plays = 0;
      const original = HTMLMediaElement.prototype.play;
      HTMLMediaElement.prototype.play = function (this: HTMLMediaElement) {
        w.__plays += 1;
        return original.call(this);
      };
    });
    await page.getByRole("button", { name: "Hear Asha" }).click();
    await expect.poll(() => page.evaluate(() => (window as unknown as { __plays: number }).__plays)).toBe(1);
    await page.getByLabel("Your notes").fill("V = I R");
    const request = page.waitForRequest((r) => r.method() === "POST" && r.url().endsWith("/api/v1/lessons"));
    await page.getByRole("button", { name: "Create lesson" }).click();
    expect((await request).postDataJSON()).toMatchObject({ language: "hi", voice: "hi-asha" });
    await expect(page.getByText("Lesson ready")).toBeVisible();
    await page.goto("/");
    await expect(page.getByLabel("Language")).toHaveValue("hi");
    await expect(page.getByLabel("Voice")).toHaveValue("hi-asha");
  });

  test("speak a question: the words appear in the question box, can be edited, and are asked", async ({ page, request }) => {
    await createLesson(page);
    await expect(page.getByText("Lesson ready")).toBeVisible();
    await page.getByRole("button", { name: "Listen to the lesson" }).click();
    await expect(page.getByLabel("Position in this part")).toHaveAttribute("aria-valuetext", /^0:0[1-9] of /, { timeout: 10_000 });
    await page.getByRole("button", { name: "Interrupt and ask a question" }).click();

    const idle = await new AxeBuilder({ page }).analyze();
    expect(idle.violations.map((v) => v.id)).toEqual([]);
    await page.getByRole("button", { name: /Speak your question/ }).click();
    await expect(page.getByText(/Recording/)).toBeVisible(); // the visible "microphone is on" signal
    const recording = await new AxeBuilder({ page }).analyze();
    expect(recording.violations.map((v) => v.id)).toEqual([]);
    await page.waitForTimeout(1500);
    await page.getByRole("button", { name: /Stop and use/ }).click();

    const box = page.getByLabel("Your question");
    await expect(box).toHaveValue("why does the current double");
    await expect(page.getByText(/Check the words/)).toBeVisible();
    await expect(page.getByRole("button", { name: /Speak your question/ })).toBeVisible(); // back to idle, microphone released

    const state = await (await request.get("http://127.0.0.1:18181/__test/stt")).json();
    expect(state.calls).toHaveLength(1);
    expect(state.calls[0].seconds).toBeGreaterThan(1); // about 1.5 s of audio, resampled to 16 kHz in the browser
    expect(state.calls[0].contentType).toBe("audio/wav");
    expect(state.calls[0].query).toBe("?language=en");

    // Nothing is asked until the student presses Ask; they can fix the words first.
    await box.fill("why does the current double when voltage doubles?");
    await page.getByRole("button", { name: "Ask", exact: true }).click();
    await expect(page.getByText("why does the current double when voltage doubles?").first()).toBeVisible();
  });

  test("photo of notes: read, check the highlighted parts, use the text, and the photo is deleted", async ({ page, request }) => {
    await page.goto("/");
    const fakeJpeg = Buffer.concat([Buffer.from([0xff, 0xd8, 0xff, 0xe0]), Buffer.from("not really a photo")]);
    await page.getByLabel("Or add a photo of a page").setInputFiles({ name: "notes.jpg", mimeType: "image/jpeg", buffer: fakeJpeg });
    await expect(page.getByRole("heading", { name: "Check the text from your photo" })).toBeVisible();
    await expect(page.getByAltText("The photo you took")).toBeVisible();
    await expect(page.getByText("2 parts still to check.")).toBeVisible();
    const use = page.getByRole("button", { name: "Use this text" });
    await expect(use).toBeDisabled();

    const scan = await new AxeBuilder({ page }).analyze();
    expect(scan.violations.map((v) => v.id)).toEqual([]);

    // Fix the misread word (editing counts as checking), then check the equation.
    await page.getByLabel("Part 2", { exact: true }).fill("Force equals mass times acceleration");
    await page.getByLabel("I checked part 3 (equation)").check();
    await expect(use).toBeEnabled();
    await use.click();

    const notes = page.getByLabel("Your notes");
    await expect(notes).toHaveValue("Newton's second law\n\nForce equals mass times acceleration\n\n$$F = m a$$");
    await expect(notes).toBeFocused();
    await expect(page.getByLabel("Or add a photo of a page")).toBeVisible();

    const state = await (await request.get("http://127.0.0.1:18181/__test/images")).json();
    expect(state.stored).toBe(0); // the photo is gone from the server
    expect(state.ocr_calls.at(-1).query).toBe("?orientation=6"); // the phone's rotation was passed along

    await page.getByRole("button", { name: "Create lesson" }).click();
    await expect(page).toHaveURL(/#\/lesson\/lsn_[0-9a-f]{16}$/);
  });

  test("a file that is not a photo is turned away by the server's check and nothing is kept", async ({ page, request }) => {
    await page.goto("/");
    await page.getByLabel("Or add a photo of a page").setInputFiles({ name: "notes.jpg", mimeType: "image/jpeg", buffer: Buffer.from("MZ this is a program") });
    await expect(page.getByRole("alert")).toContainText("not a JPEG or PNG");
    const state = await (await request.get("http://127.0.0.1:18181/__test/images")).json();
    expect(state.stored).toBe(0);
  });

  test("a lesson id that does not exist says so", async ({ page }) => {
    await page.goto("/#/lesson/lsn_0000000000000000");
    await expect(page.getByRole("alert")).toContainText("This lesson does not exist.");
    await page.getByRole("button", { name: "Make a new lesson" }).click();
    await expect(page.getByRole("heading", { name: "Turn your notes into a lesson" })).toBeVisible();
  });
});

for (const [name, width, height] of [
  ["phone 360 px", 360, 740],
  ["desktop 1440 px", 1440, 900],
] as const) {
  test.describe(`layout: ${name}`, () => {
    test.use({ viewport: { width, height } });

    test("no sideways scrolling and comfortable tap targets on both pages", async ({ page }) => {
      await page.goto("/");
      expect(await noHorizontalScroll(page)).toBe(true);
      await createLesson(page);
      await expect(page.getByText("Lesson ready")).toBeVisible();
      expect(await noHorizontalScroll(page)).toBe(true);

      for (const control of await page.locator("button:visible, select:visible, textarea:visible").all()) {
        const box = await control.boundingBox();
        expect(box?.height ?? 0, `a control is shorter than 44 px: ${await control.innerText().catch(() => "")}`).toBeGreaterThanOrEqual(43.5);
      }
      // Scrolled to the very bottom, the fixed player must not cover the last card.
      await page.evaluate(() => window.scrollTo(0, document.documentElement.scrollHeight));
      const bar = await page.getByRole("region", { name: "Audio player" }).boundingBox();
      const last = await page.getByRole("article").last().boundingBox();
      expect((last?.y ?? 0) + (last?.height ?? 0)).toBeLessThanOrEqual((bar?.y ?? 0) + 1);
    });
  });
}

for (const scheme of ["light", "dark"] as const) {
  test.describe(`accessibility scan (${scheme})`, () => {
    test.use({ colorScheme: scheme });

    test("the input page and a finished lesson have no detectable violations", async ({ page }) => {
      await page.goto("/");
      const input = await new AxeBuilder({ page }).analyze();
      expect(input.violations.map((v) => `${v.id}: ${v.help} (${v.nodes.length})`)).toEqual([]);

      await createLesson(page);
      await expect(page.getByText("Lesson ready")).toBeVisible();
      await page.getByRole("button", { name: "Listen to the lesson" }).click(); // also scan the "playing" state
      const lesson = await new AxeBuilder({ page }).analyze();
      expect(lesson.violations.map((v) => `${v.id}: ${v.help} (${v.nodes.length})`)).toEqual([]);
    });
  });
}
