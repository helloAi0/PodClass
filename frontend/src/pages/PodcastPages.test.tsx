import { render, screen, waitFor, within } from "@testing-library/react";
import userEvent from "@testing-library/user-event";
import { describe, expect, it, vi } from "vitest";
import { ApiError, type ApiClient } from "../api/client";
import type { Podcast, VoiceList } from "../api/types";
import { POD_ID, podTurn, podcast, voicedPodcast } from "../test/fakes";
import { PodcastPage } from "./PodcastPage";
import { PodcastStudioPage } from "./PodcastStudioPage";

const VOICES: VoiceList = {
  voices: [
    { id: "en-maya", name: "Maya", language: "en", description: "warm", available: true },
    { id: "en-daniel", name: "Daniel", language: "en", description: "calm", available: true },
    { id: "en-eli", name: "Eli", language: "en", description: "bright", available: true },
    { id: "hi-asha", name: "Asha", language: "hi", description: "clear", available: true },
  ],
  default_voice: { en: "en-maya", hi: "hi-asha" },
};

/** A fake server: getPodcast walks through `states`, then repeats the last one. */
function fakeApi(states: Podcast[], over: Record<string, unknown> = {}) {
  let n = 0;
  const api = {
    getVoices: vi.fn(() => Promise.resolve(VOICES)),
    listPodcasts: vi.fn(() => Promise.resolve([])),
    getPodcast: vi.fn(() => Promise.resolve(states[Math.min(n++, states.length - 1)] as Podcast)),
    createPodcast: vi.fn((_request: unknown) => Promise.resolve({ id: POD_ID })),
    savePodcastScript: vi.fn((_id: string, _script: unknown) => Promise.resolve(podcast())),
    setPodcastVoices: vi.fn((_id: string, _voices: Record<string, string>) => Promise.resolve({})),
    renderPodcast: vi.fn((_id: string) => Promise.resolve()),
    cancelPodcastRender: vi.fn((_id: string) => Promise.resolve()),
    cancelPodcast: vi.fn((_id: string) => Promise.resolve()),
    deletePodcast: vi.fn((_id: string) => Promise.resolve()),
    audioUrl: (path: string | null) => path,
    ...over,
  };
  return api as unknown as Omit<ApiClient, keyof typeof api> & typeof api;
}

describe("PodcastStudioPage", () => {
  it("starts a podcast with the chosen hosts, length and voices", async () => {
    const api = fakeApi([podcast()]);
    const onCreated = vi.fn();
    render(<PodcastStudioPage api={api} onCreated={onCreated} />);
    const user = userEvent.setup();
    expect(screen.getByRole("button", { name: "Write the podcast" })).toBeDisabled();
    await user.type(screen.getByLabelText("Notes for the podcast"), "  Batteries store energy.  ");
    await user.clear(screen.getByLabelText("Length in minutes"));
    await user.type(screen.getByLabelText("Length in minutes"), "7");
    await user.click(screen.getByLabelText(/^Two: presenter and expert/));
    await user.click(await screen.findByText("Choose the voices (optional)"));
    await user.selectOptions(screen.getByLabelText("Expert's voice"), "en-eli");
    expect(screen.queryByLabelText("Curious student's voice")).toBeNull(); // only for 3 hosts
    await user.click(screen.getByRole("button", { name: "Write the podcast" }));
    await waitFor(() => expect(onCreated).toHaveBeenCalledWith(POD_ID));
    expect(api.createPodcast).toHaveBeenCalledWith({
      notes: "Batteries store energy.",
      language: "en",
      hosts: 2,
      minutes: 7,
      voices: { expert: "en-eli" },
    });
  });

  it("sends no voices when none were chosen, and a Hindi podcast offers only Hindi voices", async () => {
    const api = fakeApi([podcast()]);
    render(<PodcastStudioPage api={api} onCreated={() => undefined} />);
    const user = userEvent.setup();
    await user.selectOptions(screen.getByLabelText("Language"), "hi");
    await user.click(await screen.findByText("Choose the voices (optional)"));
    const options = within(screen.getByLabelText("Presenter's voice")).getAllByRole("option").map((o) => o.textContent);
    expect(options.some((o) => o?.startsWith("Asha"))).toBe(true);
    expect(options.some((o) => o?.startsWith("Maya"))).toBe(false);
    await user.type(screen.getByLabelText("Notes for the podcast"), "बैटरी");
    await user.click(screen.getByRole("button", { name: "Write the podcast" }));
    await waitFor(() => expect(api.createPodcast).toHaveBeenCalled());
    expect(api.createPodcast.mock.calls[0]?.[0]).toEqual({ notes: "बैटरी", language: "hi", hosts: 3, minutes: 5 });
  });

  it("refuses a length outside 1 to 30 minutes and shows the server's refusal", async () => {
    const api = fakeApi([podcast()], { createPodcast: vi.fn(() => Promise.reject(new ApiError(400, "invalid_argument", "voices must be different", false))) });
    render(<PodcastStudioPage api={api} onCreated={() => undefined} />);
    const user = userEvent.setup();
    await user.type(screen.getByLabelText("Notes for the podcast"), "Notes");
    await user.clear(screen.getByLabelText("Length in minutes"));
    await user.type(screen.getByLabelText("Length in minutes"), "45");
    expect(screen.getByText(/whole number of minutes from 1 to 30/)).toBeInTheDocument();
    expect(screen.getByRole("button", { name: "Write the podcast" })).toBeDisabled();
    await user.clear(screen.getByLabelText("Length in minutes"));
    await user.type(screen.getByLabelText("Length in minutes"), "5");
    await user.click(screen.getByRole("button", { name: "Write the podcast" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("voices must be different");
    expect(screen.getByRole("button", { name: "Write the podcast" })).toBeEnabled(); // can try again
  });

  it("lists earlier podcasts", async () => {
    const api = fakeApi([podcast()], {
      listPodcasts: vi.fn(() => Promise.resolve([{ id: POD_ID, status: "ready", title: "Batteries", language: "en", hosts: 3, minutes: 5, turn_count: 6, created_at: 1 }])),
    });
    render(<PodcastStudioPage api={api} onCreated={() => undefined} />);
    expect(await screen.findByRole("link", { name: "Batteries" })).toHaveAttribute("href", `#/podcast/${POD_ID}`);
  });
});

describe("PodcastPage", () => {
  const page = (api: ApiClient, onGone = vi.fn()) => render(<PodcastPage api={api} podcastId={POD_ID} onGone={onGone} pollMs={5} />);

  it("shows progress while the script is written, then the script", async () => {
    const api = fakeApi([podcast({ status: "generating", title: "", turns: [] }), podcast({ status: "generating", title: "", turns: [] }), podcast()]);
    page(api);
    expect(await screen.findByText(/Writing the script/)).toBeInTheDocument();
    expect(await screen.findByRole("heading", { level: 1, name: "How a battery works" })).toBeInTheDocument();
    expect(screen.getByLabelText("Presenter, part 1")).toHaveValue("Words of turn 0.");
    expect(screen.getByLabelText("Curious student, part 2")).toBeInTheDocument();
    expect(api.getPodcast.mock.calls.length).toBeGreaterThanOrEqual(3);
  });

  it("saves an edited script with each turn's speaker and trimmed text", async () => {
    const saved = podcast({ title: "New title", turns: [0, 1, 2, 3, 4, 5].map((i) => podTurn(i, i === 2 ? { text: "A better line for the expert." } : {})) });
    const api = fakeApi([podcast()], { savePodcastScript: vi.fn(() => Promise.resolve(saved)) });
    page(api);
    const user = userEvent.setup();
    const save = await screen.findByRole("button", { name: "Save script" });
    expect(save).toBeDisabled();
    await user.clear(screen.getByLabelText("Expert, part 3"));
    await user.type(screen.getByLabelText("Expert, part 3"), "  A better line for the expert.  ");
    await user.clear(screen.getByLabelText("Title"));
    await user.type(screen.getByLabelText("Title"), "New title");
    expect(screen.getByRole("button", { name: "Voice the episode" })).toBeDisabled(); // unsaved changes
    await user.click(screen.getByRole("button", { name: "Save script" }));
    await waitFor(() => expect(api.savePodcastScript).toHaveBeenCalled());
    const [id, script] = api.savePodcastScript.mock.calls[0] as unknown as [string, { title: string; language: string; turns: Array<{ speaker: string; text: string }> }];
    expect(id).toBe(POD_ID);
    expect(script.title).toBe("New title");
    expect(script.turns.map((t) => t.speaker)).toEqual(["presenter", "student", "expert", "student", "expert", "presenter"]);
    expect(script.turns[2]?.text).toBe("A better line for the expert.");
    await waitFor(() => expect(screen.getByRole("button", { name: "Save script" })).toBeDisabled());
    expect(screen.getByRole("button", { name: "Voice the episode" })).toBeEnabled();
  });

  it("shows every problem when the server refuses a script, and keeps the person's text", async () => {
    const refuse = new ApiError(422, "invalid_script", "the presenter must speak last; turn 3 is empty", false);
    const api = fakeApi([podcast()], { savePodcastScript: vi.fn(() => Promise.reject(refuse)) });
    page(api);
    const user = userEvent.setup();
    await user.type(await screen.findByLabelText("Presenter, part 1"), " more");
    await user.click(screen.getByRole("button", { name: "Save script" }));
    expect(await screen.findByRole("alert")).toHaveTextContent("the presenter must speak last; turn 3 is empty");
    expect(screen.getByLabelText("Presenter, part 1")).toHaveValue("Words of turn 0. more");
    await user.click(screen.getByRole("button", { name: "Discard changes" }));
    expect(screen.getByLabelText("Presenter, part 1")).toHaveValue("Words of turn 0.");
  });

  it("voices the episode: progress, then a player and a download link", async () => {
    const mid = podcast({
      audio: { status: "rendering", url: null, duration_ms: null, error: null },
      turns: [0, 1, 2, 3, 4, 5].map((i) => podTurn(i, i < 2 ? { audio_url: `/api/v1/audio/${"c".repeat(64)}.wav`, duration_ms: 2000 } : {})),
    });
    let server: Podcast = podcast(); // what the fake server says right now; the test moves it on
    const api = fakeApi([], {
      getPodcast: vi.fn(() => Promise.resolve(server)),
      renderPodcast: vi.fn((_id: string) => {
        server = mid;
        return Promise.resolve();
      }),
    });
    page(api);
    const user = userEvent.setup();
    await user.click(await screen.findByRole("button", { name: "Voice the episode" }));
    expect(api.renderPodcast).toHaveBeenCalledWith(POD_ID);
    expect(await screen.findByText(/Voicing the episode: 2 of 6 parts done/)).toBeInTheDocument();
    expect(screen.getByRole("progressbar", { name: "Voicing progress" })).toHaveAttribute("value", "2");
    expect(screen.queryByLabelText("Podcast episode")).toBeNull();
    server = voicedPodcast();
    const player = await screen.findByLabelText("Podcast episode");
    expect(player.tagName).toBe("AUDIO");
    expect(player).toHaveAttribute("src", `/api/v1/audio/${"d".repeat(64)}.wav`);
    const download = screen.getByRole("link", { name: /Download the episode/ });
    expect(download).toHaveAttribute("href", `/api/v1/audio/${"d".repeat(64)}.wav`);
    expect(download).toHaveAttribute("download", "how-a-battery-works.wav");
    expect(screen.getByText(/Length 0:14/)).toBeInTheDocument();
  });

  it("can cancel voicing, and offers to try again after a failure", async () => {
    const rendering = podcast({ audio: { status: "rendering", url: null, duration_ms: null, error: null } });
    const failed = podcast({ audio: { status: "failed", url: null, duration_ms: null, error: { code: "provider_unavailable", message: "voice engine crashed" } } });
    let server = rendering;
    const api = fakeApi([], {
      getPodcast: vi.fn(() => Promise.resolve(server)),
      cancelPodcastRender: vi.fn((_id: string) => {
        server = failed;
        return Promise.resolve();
      }),
    });
    page(api);
    await userEvent.setup().click(await screen.findByRole("button", { name: "Cancel voicing" }));
    expect(api.cancelPodcastRender).toHaveBeenCalledWith(POD_ID);
    expect(await screen.findByRole("alert")).toHaveTextContent("voice engine crashed");
    expect(screen.getByRole("button", { name: "Voice the episode" })).toBeEnabled();
  });

  it("highlights the speaking turn while the episode plays and plays from a chosen turn", async () => {
    const api = fakeApi([voicedPodcast()]);
    page(api);
    const user = userEvent.setup();
    const player = (await screen.findByLabelText("Podcast episode")) as HTMLAudioElement;
    const play = vi.spyOn(player, "play").mockResolvedValue(undefined);
    Object.defineProperty(player, "currentTime", { value: 5, writable: true });
    player.dispatchEvent(new Event("timeupdate"));
    await waitFor(() => expect(screen.getByLabelText("Expert, part 3").closest("li")).toHaveAttribute("aria-current", "true"));
    await user.click(screen.getByRole("button", { name: "Play from Curious student, part 4" }));
    expect(player.currentTime).toBeCloseTo(7.2);
    expect(play).toHaveBeenCalled();
  });

  it("changes a voice, and shows the server's reason when two hosts would share one", async () => {
    const api = fakeApi([podcast()], {
      setPodcastVoices: vi.fn((_id: string, v: Record<string, string>) =>
        v["expert"] === "en-maya" ? Promise.reject(new ApiError(400, "invalid_argument", "each host needs a different voice", false)) : Promise.resolve(v)),
    });
    page(api);
    const user = userEvent.setup();
    const expert = await screen.findByLabelText("Expert's voice");
    expect(expert).toHaveValue("en-daniel");
    await user.selectOptions(expert, "en-eli");
    expect(api.setPodcastVoices).toHaveBeenCalledWith(POD_ID, { expert: "en-eli" });
    await user.selectOptions(screen.getByLabelText("Expert's voice"), "en-maya");
    expect(await screen.findByRole("alert")).toHaveTextContent("each host needs a different voice");
  });

  it("shows a failed script, a missing podcast and a server that cannot be reached", async () => {
    const failed = fakeApi([podcast({ status: "failed", turns: [], error: { code: "parse_error", message: "the script broke the rules" } })]);
    const { unmount } = page(failed);
    expect(await screen.findByRole("alert")).toHaveTextContent("the script broke the rules");
    expect(screen.getByRole("link", { name: "Start a new podcast" })).toBeInTheDocument();
    unmount();

    const missing = fakeApi([podcast()], { getPodcast: vi.fn(() => Promise.reject(new ApiError(404, "not_found", "no such podcast", false))) });
    const second = page(missing);
    expect(await screen.findByRole("heading", { name: "Podcast not found" })).toBeInTheDocument();
    second.unmount();

    const down = fakeApi([podcast()], { getPodcast: vi.fn(() => Promise.reject(new ApiError(0, "network", "cannot reach the PodClass server", true))) });
    page(down);
    expect(await screen.findByRole("alert")).toHaveTextContent("cannot reach the PodClass server");
  });

  it("deletes the podcast and leaves the page", async () => {
    const api = fakeApi([podcast()]);
    const onGone = vi.fn();
    page(api, onGone);
    await userEvent.setup().click(await screen.findByRole("button", { name: "Delete this podcast" }));
    await waitFor(() => expect(onGone).toHaveBeenCalled());
    expect(api.deletePodcast).toHaveBeenCalledWith(POD_ID);
  });

  it("cancels a script that is still being written", async () => {
    const writing = podcast({ status: "generating", title: "", turns: [] });
    let server = writing;
    const api = fakeApi([], {
      getPodcast: vi.fn(() => Promise.resolve(server)),
      cancelPodcast: vi.fn((_id: string) => {
        server = podcast({ status: "cancelled", title: "", turns: [] });
        return Promise.resolve();
      }),
    });
    page(api);
    await userEvent.setup().click(await screen.findByRole("button", { name: "Cancel" }));
    expect(api.cancelPodcast).toHaveBeenCalledWith(POD_ID);
    expect(await screen.findByText("This podcast was cancelled.")).toBeInTheDocument();
  });
});
