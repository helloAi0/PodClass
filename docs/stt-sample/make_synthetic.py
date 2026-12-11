#!/usr/bin/env python3
"""Makes the synthetic part of the speech-to-text test set with PodClass's own English voices.

Usage: make_synthetic.py <podclass-cli> <env-file> <out-folder>
Writes 16 kHz mono 16-bit WAVs: <id>-maya.wav, <id>-daniel.wav and <id>-maya-noisy.wav (white noise at about 10 dB
signal-to-noise). The noise is generated with a fixed seed, so the set is the same on every run.
SYNTHETIC speech is easier for a recogniser than people talking: use it to compare settings, not to promise accuracy.
"""
import array, math, os, random, subprocess, sys, wave

cli, env, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
here = os.path.dirname(os.path.abspath(__file__))
VOICES = {"maya": 3, "daniel": 24}  # speaker ids of en-maya and en-daniel (see LICENCE_INVENTORY.md)

def read(path):
    with wave.open(path) as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2
        return w.getframerate(), array.array("h", w.readframes(w.getnframes()))

def to16k(rate, samples):
    ratio = rate / 16000
    n = int(len(samples) / ratio)
    out_ = array.array("h")
    for o in range(n):  # average the input samples that fall into each output sample
        a, b = int(o * ratio), max(int(o * ratio) + 1, int((o + 1) * ratio))
        out_.append(int(sum(samples[a:b]) / (b - a)))
    return out_

def write(path, samples):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(samples.tobytes())

def noisy(samples, snr_db, seed):
    rnd = random.Random(seed)
    power = sum(s * s for s in samples) / len(samples)
    sigma = math.sqrt(power / (10 ** (snr_db / 10)))
    return array.array("h", [max(-32768, min(32767, int(s + rnd.gauss(0, sigma)))) for s in samples])

for line in open(os.path.join(here, "questions.tsv"), encoding="utf-8"):
    qid, text = line.rstrip("\n").split("\t")
    for name, speaker in VOICES.items():
        tmp = os.path.join(out, f"{qid}-{name}-24k.wav")
        subprocess.run([cli, "speak", text, "--out", tmp, "--speaker", str(speaker), "--env-file", env], check=True, capture_output=True)
        clean = to16k(*read(tmp))
        os.remove(tmp)
        write(os.path.join(out, f"{qid}-{name}.wav"), clean)
        if name == "maya":
            write(os.path.join(out, f"{qid}-maya-noisy.wav"), noisy(clean, 10, seed=int(qid[1:])))
print("done")
