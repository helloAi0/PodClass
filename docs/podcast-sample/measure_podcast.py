#!/usr/bin/env python3
"""Acceptance measurements for the podcast studio, against a RUNNING PodClass server.

  measure_podcast.py --base http://127.0.0.1:8080 [--cases 2:1,3:1,3:3,2:5,3:5] [--wpm 180]
                     [--fake-script-file PATH]   (sandbox only: the server's fake model serves this file)
                     [--stt] [--json out.json]

For every case "hosts:minutes" it makes an episode, voices it, and measures:
  * length of the finished episode against the minutes asked for (the +-10 % criterion),
  * speaking pace (words per minute, with and without the pauses),
  * the voice of each host (median pitch and brightness; needs numpy, else skipped),
  * how early each `podcast.turn.ready` event arrived (turns stream while voicing),
  * with --stt: what the server's own speech-to-text hears in each turn, as word error rate against the script
    (proves the audio says what the script says; needs ffmpeg and a speech-to-text model on the server).
Then one edit test on a 3-host 1-minute episode: change one turn, voice again, check that only that turn was
voiced again, that the episode changed, and (with --stt) that the new words are really spoken.

Without --fake-script-file the server's real model writes the scripts: then the script length is the model's, and
the report says by how much it differs from the word budget. Standard library only (numpy optional).
"""
import argparse, io, json, re, subprocess, sys, threading, time, urllib.error, urllib.request, wave

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
try:
    from sample_scripts import build_script, total_words
except ImportError:  # pragma: no cover
    build_script = None

try:
    import numpy as np
except ImportError:
    np = None


def call(base, method, path, body=None, raw=None, ctype="application/json", timeout=60):
    """One request. A 429 (the server's per-client rate limit) is waited out, as any polite client should."""
    data = raw if raw is not None else (json.dumps(body).encode() if body is not None else None)
    for attempt in range(40):
        req = urllib.request.Request(base + path, data=data, method=method, headers={"Content-Type": ctype} if data is not None else {})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                payload = r.read()
                return r.status, (json.loads(payload) if payload and r.headers.get_content_type() == "application/json" else payload)
        except urllib.error.HTTPError as e:
            payload = e.read()
            if e.code == 429 and attempt < 39:
                time.sleep(min(float(e.headers.get("Retry-After", "1") or 1), 10))
                continue
            try:
                return e.code, json.loads(payload)
            except ValueError:
                return e.code, payload


def wait(base, pid, field, done, limit=900):
    t0 = time.time()
    while time.time() - t0 < limit:
        s, p = call(base, "GET", f"/api/v1/podcasts/{pid}")
        value = p["status"] if field == "status" else p["audio"]["status"]
        if value in done:
            return p
        time.sleep(0.5)
    raise SystemExit(f"timed out waiting for {pid} ({field})")


def listen(base, pid, arrivals, stop):
    """Collects the arrival time of every podcast.turn.ready event."""
    try:
        with urllib.request.urlopen(base + f"/api/v1/podcasts/{pid}/events", timeout=900) as r:
            event = None
            for line in r:
                if stop.is_set():
                    return
                line = line.decode().strip()
                if line.startswith("event:"):
                    event = line[6:].strip()
                elif line.startswith("data:") and event == "podcast.turn.ready":
                    arrivals.append(time.time())
                elif line.startswith("data:") and event in ("podcast.rendered", "podcast.failed", "podcast.cancelled"):
                    return
    except Exception:
        pass


def fetch(base, url):
    s, b = call(base, "GET", url, timeout=120)
    assert s == 200, (s, url)
    return b


def wav_info(data):
    with wave.open(io.BytesIO(data)) as w:
        n, rate = w.getnframes(), w.getframerate()
        pcm = w.readframes(n)
    return n / rate, rate, pcm


def voice_stats(pcm, rate):
    """Median pitch (Hz) of voiced frames and mean spectral centroid (Hz). None without numpy."""
    if np is None:
        return None
    x = np.frombuffer(pcm, dtype="<i2").astype(np.float64) / 32768.0
    frame, hop = int(0.04 * rate), int(0.02 * rate)
    lo, hi = int(rate / 300), int(rate / 70)
    pitches, centroids = [], []
    for i in range(0, len(x) - frame, hop):
        f = x[i : i + frame] * np.hanning(frame)
        if np.sqrt(np.mean(f * f)) < 0.02:
            continue
        ac = np.correlate(f, f, "full")[frame - 1 :]
        if ac[0] <= 0:
            continue
        k = lo + int(np.argmax(ac[lo:hi]))
        if ac[k] / ac[0] > 0.45:
            pitches.append(rate / k)
        mag = np.abs(np.fft.rfft(f))
        freqs = np.fft.rfftfreq(frame, 1 / rate)
        centroids.append(float((mag * freqs).sum() / max(mag.sum(), 1e-9)))
    if not pitches:
        return None
    return {"pitch_hz": round(float(np.median(pitches)), 1), "centroid_hz": round(float(np.mean(centroids)), 1)}


def norm(text):
    return re.sub(r"[^\w\s']", " ", text.lower().replace("’", "'")).split()


def wer(ref, hyp):
    r, h = norm(ref), norm(hyp)
    d = list(range(len(h) + 1))
    for i in range(1, len(r) + 1):
        prev, d[0] = d[0], i
        for j in range(1, len(h) + 1):
            cur = d[j]
            d[j] = min(d[j] + 1, d[j - 1] + 1, prev + (r[i - 1] != h[j - 1]))
            prev = cur
    return d[len(h)] / max(len(r), 1)


def transcribe(base, wav_bytes):
    """Server STT needs 16 kHz mono 16-bit with a real length in the header; ffmpeg converts the 24 kHz turn audio
    through temporary files (a pipe would leave the length unknown)."""
    import os, tempfile
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        open(src, "wb").write(wav_bytes)
        try:
            p = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-ar", "16000", "-ac", "1", "-sample_fmt", "s16", dst], capture_output=True)
        except FileNotFoundError:
            return None
        if p.returncode != 0:
            return None
        s, b = call(base, "POST", "/api/v1/stt?language=en", raw=open(dst, "rb").read(), ctype="audio/wav", timeout=120)
    return b["text"] if s == 200 else None


def make(base, hosts, minutes, wpm, fake_file):
    notes = "A battery stores chemical energy in two different metals and a liquid, and releases it as an electric current."
    if fake_file:
        script = build_script(minutes * wpm, hosts)
        open(fake_file, "w").write(json.dumps(script))
    s, b = call(base, "POST", "/api/v1/podcasts", {"notes": notes, "hosts": hosts, "minutes": minutes})
    assert s == 202, (s, b)
    p = wait(base, b["id"], "status", {"ready", "failed", "cancelled"})
    if p["status"] != "ready":
        raise SystemExit(f"script failed: {p.get('error')}")
    return p


def render(base, pid, want_events=True):
    arrivals, stop = [], threading.Event()
    t = threading.Thread(target=listen, args=(base, pid, arrivals, stop), daemon=True)
    started = time.time()
    s, b = call(base, "POST", f"/api/v1/podcasts/{pid}/render")
    assert s == 202, (s, b)
    if want_events:
        t.start()
    p = wait(base, pid, "audio", {"done", "failed", "cancelled"})
    took = time.time() - started
    if want_events:
        t.join(timeout=5)
    stop.set()
    if p["audio"]["status"] != "done":
        raise SystemExit(f"voicing failed: {p['audio']}")
    return p, took, [round(a - started, 2) for a in arrivals]


def run_case(base, hosts, minutes, wpm, fake_file, use_stt):
    p = make(base, hosts, minutes, wpm, fake_file)
    words = sum(len(t["text"].split()) for t in p["turns"])
    done, took, arrivals = render(base, p["id"])
    ep = done["audio"]["duration_ms"] / 1000
    turn_s = sum(t["duration_ms"] for t in done["turns"]) / 1000
    row = {
        "hosts": hosts, "minutes": minutes, "turns": len(done["turns"]), "words": words, "budget_words": minutes * wpm,
        "episode_s": round(ep, 1), "target_s": minutes * 60, "ratio": round(ep / (minutes * 60), 3),
        "wpm_with_pauses": round(words / (ep / 60), 1), "wpm_speech_only": round(words / (turn_s / 60), 1),
        "render_s": round(took, 1), "realtime_x": round(ep / took, 2), "voices": done["voices"],
        "first_turn_event_s": arrivals[0] if arrivals else None, "last_turn_event_s": arrivals[-1] if arrivals else None,
        "turn_events": len(arrivals),
    }
    # voices: pool the audio of each role
    pools = {}
    for t in done["turns"]:
        pools.setdefault(t["speaker"], []).append(fetch(base, t["audio_url"]))
    stats = {}
    for role, files in pools.items():
        pcm, rate = b"", 24000
        for f in files:
            _, rate, x = wav_info(f)
            pcm += x
        stats[role] = voice_stats(pcm, rate)
    row["voice_stats"] = stats
    if use_stt and minutes <= 1:
        errs, nwords = 0.0, 0
        for t in done["turns"]:
            heard = transcribe(base, fetch(base, t["audio_url"]))
            if heard is None:
                row["stt"] = "unavailable"
                break
            n = len(norm(t["text"]))
            errs += wer(t["text"], heard) * n
            nwords += n
        else:
            row["stt_wer_percent"] = round(100 * errs / max(nwords, 1), 1)
    # keep the episode for listening
    row["_episode_bytes"] = fetch(base, done["audio"]["url"])
    row["_id"] = p["id"]
    return row


def edit_test(base, wpm, fake_file, use_stt):
    p = make(base, 3, 1, wpm, fake_file)
    first, _, _ = render(base, p["id"], want_events=False)
    old = [t["audio_url"] for t in first["turns"]]
    idx = 2  # an expert turn
    new_text = "Zinc and copper are the two metals inside a simple lemon battery, and the lemon juice carries the charge between them."
    turns = [{"speaker": t["speaker"], "text": (new_text if t["index"] == idx else t["text"])} for t in first["turns"]]
    s, b = call(base, "PUT", f"/api/v1/podcasts/{p['id']}/script", {"title": first["title"], "language": "en", "turns": turns})
    assert s == 200, (s, b)
    after_edit = b
    second, _, _ = render(base, p["id"], want_events=False)
    new = [t["audio_url"] for t in second["turns"]]
    result = {
        "status_after_edit": after_edit["audio"]["status"],
        "turns_voiced_again": [i for i in range(len(old)) if old[i] != new[i]],
        "episode_changed": first["audio"]["url"] != second["audio"]["url"],
        "episode_s_before": first["audio"]["duration_ms"] / 1000, "episode_s_after": second["audio"]["duration_ms"] / 1000,
    }
    if use_stt:
        heard = transcribe(base, fetch(base, second["turns"][idx]["audio_url"]))
        result["heard_new_turn"] = heard
        if heard is not None:
            result["new_words_heard"] = [w for w in ("zinc", "copper", "lemon") if w in heard.lower()]
            result["wer_percent"] = round(100 * wer(new_text, heard), 1)
        old_heard = transcribe(base, fetch(base, first["turns"][idx]["audio_url"]))
        result["old_turn_heard"] = old_heard
    return result


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", required=True)
    ap.add_argument("--cases", default="2:1,3:1,3:3,2:5,3:5")
    ap.add_argument("--wpm", type=int, default=180)
    ap.add_argument("--fake-script-file")
    ap.add_argument("--stt", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("--save-episodes", help="folder: write each episode as <hosts>host-<minutes>min.wav")
    a = ap.parse_args()
    if a.fake_script_file and build_script is None:
        raise SystemExit("sample_scripts.py must be next to this file")
    rows = []
    for c in a.cases.split(","):
        h, m = (int(x) for x in c.split(":"))
        print(f"case {h} hosts, {m} min ...", flush=True)
        r = run_case(a.base.rstrip("/"), h, m, a.wpm, a.fake_script_file, a.stt)
        if a.save_episodes:
            import os
            os.makedirs(a.save_episodes, exist_ok=True)
            open(os.path.join(a.save_episodes, f"{h}host-{m}min.wav"), "wb").write(r["_episode_bytes"])
        r.pop("_episode_bytes"), r.pop("_id")
        print(json.dumps(r), flush=True)
        rows.append(r)
    print("edit test ...", flush=True)
    edit = edit_test(a.base.rstrip("/"), a.wpm, a.fake_script_file, a.stt)
    print(json.dumps(edit), flush=True)
    if a.json:
        json.dump({"cases": rows, "edit": edit}, open(a.json, "w"), indent=1)


if __name__ == "__main__":
    main()
