#!/usr/bin/env python3
"""Word error rate of a running PodClass server's /api/v1/stt on the fixed set.

Usage: measure_wer.py <server-url> <synthetic-folder> [human-folder-with-0.wav-1.wav] [--json out.json]
Words are compared after lower-casing and removing punctuation (the model adds capitals and commas; those are not
recognition errors). Digits and symbols are NOT normalised, so "2" against "two" counts as an error.
WER = (substitutions + deletions + insertions) / words in the reference, from a word-level edit distance.
"""
import json, os, re, sys, time, urllib.request

def words(text):
    return re.sub(r"[^\w\s']", " ", text.lower().replace("’", "'")).split()

def edits(ref, hyp):
    d = list(range(len(hyp) + 1))
    for i in range(1, len(ref) + 1):
        prev, d[0] = d[0], i
        for j in range(1, len(hyp) + 1):
            cur = d[j]
            d[j] = min(d[j] + 1, d[j - 1] + 1, prev + (ref[i - 1] != hyp[j - 1]))
            prev = cur
    return d[len(hyp)]

def transcribe(url, path):
    req = urllib.request.Request(url + "/api/v1/stt?language=en", data=open(path, "rb").read(), headers={"Content-Type": "audio/wav"})
    t = time.time()
    with urllib.request.urlopen(req, timeout=120) as r:
        body = json.load(r)
    return body["text"], time.time() - t, body["duration_ms"] / 1000

here = os.path.dirname(os.path.abspath(__file__))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
url, synth = args[0], args[1]
human = args[2] if len(args) > 2 else None
out_json = sys.argv[sys.argv.index("--json") + 1] if "--json" in sys.argv else None

groups = {}  # condition -> [errors, ref words, seconds of audio, seconds of work]
rows = []
def run(cond, ref_text, path):
    ref = words(ref_text)
    text, took, dur = transcribe(url, path)
    e = edits(ref, words(text))
    g = groups.setdefault(cond, [0, 0, 0.0, 0.0]); g[0] += e; g[1] += len(ref); g[2] += dur; g[3] += took
    rows.append({"condition": cond, "file": os.path.basename(path), "errors": e, "ref_words": len(ref), "reference": ref_text, "heard": text})

for line in open(os.path.join(here, "questions.tsv"), encoding="utf-8"):
    qid, ref = line.rstrip("\n").split("\t")
    for cond, suffix in (("synthetic, voice Maya", "maya"), ("synthetic, voice Daniel", "daniel"), ("synthetic, Maya + noise (10 dB)", "maya-noisy")):
        run(cond, ref, os.path.join(synth, f"{qid}-{suffix}.wav"))
if human:
    for line in open(os.path.join(here, "human.tsv"), encoding="utf-8"):
        hid, ref = line.rstrip("\n").split("\t")
        run("human reading (LibriSpeech)", ref, os.path.join(human, f"{hid[1:] and int(hid[1:]) - 1}.wav"))

print(f"{'condition':36} {'files':>5} {'words':>6} {'errors':>6} {'WER':>7} {'speed':>8}")
tot_e = tot_w = 0
for cond, (e, w, dur, took) in groups.items():
    n = sum(1 for r in rows if r["condition"] == cond)
    print(f"{cond:36} {n:5d} {w:6d} {e:6d} {100 * e / w:6.1f}% {dur / took:6.1f}x")
    tot_e += e; tot_w += w
print(f"{'ALL':36} {len(rows):5d} {tot_w:6d} {tot_e:6d} {100 * tot_e / tot_w:6.1f}%")
for r in rows:
    if r["errors"]:
        print(f"  {r['file']}: {r['errors']} error(s)\n    said : {r['reference']}\n    heard: {r['heard']}")
if out_json:
    json.dump({"groups": {k: {"errors": v[0], "words": v[1], "audio_seconds": v[2], "work_seconds": v[3]} for k, v in groups.items()}, "rows": rows}, open(out_json, "w"), indent=1)
