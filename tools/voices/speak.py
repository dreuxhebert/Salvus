#!/usr/bin/env python3
"""Records the voices: reads the list from salvus_lines, speaks what is new and packs everything
into app/assets/voices/voices.pack.

    cmake --build build --target salvus_lines && build/bin/salvus_lines > lines.tsv
    python3 tools/voices/speak.py lines.tsv --model DIR --keep DIR

Needs numpy, soundfile and sherpa-onnx, and the Supertonic 3 speech model in --model. Recordings are
kept in --keep, so a second run only speaks the new phrases.
"""
import argparse, hashlib, io, os, re
from collections import defaultdict
import numpy as np
import soundfile as sf

RATE = 16000                    # kRate in app/voices.cpp; more than a radio carries
GROUP = 40                      # clips in one ogg file, whose header would be most of a single short clip
SPEAKER = {0: 8, 1: 5, 2: 0, 3: 3, 4: 2, 5: 6, 6: 1}     # Voice in app/talk.hpp -> speaker of the model
SHORT = {"min": "minutes", "mm": "millimeters", "km": "kilometers", "m": "meters", "s": "seconds", "h": "hours"}


def spoken(phrase):
    text = re.sub(r"^(min|mm|km|m|s|h)\b", lambda m: SHORT[m[0]], phrase)
    return text if text[-1] in ".!?," else text + "."


def trim(x, rate):
    loud = np.sqrt(np.convolve(x * x, np.ones(rate // 100) / (rate // 100), "same"))
    at = np.flatnonzero(loud > 0.02 * loud.max())
    x = x[max(0, at[0] - rate // 100):at[-1] + rate // 40].copy()
    n = rate // 200
    x[:n] *= np.linspace(0, 1, n)
    x[-n:] *= np.linspace(1, 0, n)
    return x


def resample(x, rate):
    f = np.fft.rfft(np.pad(x, (0, rate // 10)))
    n = int(round((len(x) + rate // 10) * RATE / rate))
    y = np.fft.irfft(f[:n // 2 + 1], n) * n / (len(x) + rate // 10)
    return y[:int(len(x) * RATE / rate)]


class Speaker:
    def __init__(self, model, threads):
        import sherpa_onnx as so
        self.so = so
        parts = ["duration_predictor.onnx", "text_encoder.onnx", "vector_estimator.onnx", "vocoder.onnx", "tts.json", "unicode_indexer.bin", "voice.bin"]
        model = so.OfflineTtsSupertonicModelConfig(*[os.path.join(model, p) for p in parts])
        self.tts = so.OfflineTts(so.OfflineTtsConfig(model=so.OfflineTtsModelConfig(supertonic=model, num_threads=threads)))

    def say(self, voice, phrase):
        for speed in (1.12, 0.95, 0.8):                 # the model rushes some short phrases
            how = self.so.GenerationConfig()
            how.sid, how.speed, how.num_steps, how.extra = SPEAKER[voice], speed, 8, {"lang": "en"}
            a = self.tts.generate(spoken(phrase), how)
            x = resample(trim(np.array(a.samples, dtype=np.float32), a.sample_rate), a.sample_rate)
            if len(x) > RATE * max(0.25, 0.042 * len(phrase)):
                break
        loud = np.sqrt(np.mean(x[np.abs(x) > 0.05 * np.abs(x).max()] ** 2))
        return np.clip(x * 0.12 / loud, -0.95, 0.95)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("lines")
    ap.add_argument("--model", required=True)
    ap.add_argument("--keep", required=True)
    ap.add_argument("--part", default="0/1", help="speak only every n-th phrase and don't pack, to share the work: 0/2, 1/2")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "../../app/assets/voices/voices.pack"))
    o = ap.parse_args()
    os.makedirs(o.keep, exist_ok=True)
    lines = [(int(v), p) for v, p in (l.rstrip("\n").split("\t") for l in open(o.lines, encoding="utf-8"))]
    part, parts = map(int, o.part.split("/"))
    path = lambda v, p: os.path.join(o.keep, hashlib.sha1(f"{SPEAKER[v]} {spoken(p)}".encode()).hexdigest()[:16] + ".wav")
    todo = [l for l in lines[part::parts] if not os.path.exists(path(*l))]
    speaker = Speaker(o.model, max(1, (os.cpu_count() or 2) // parts)) if todo else None
    for v, p in todo:
        name = path(v, p)
        sf.write(name + ".tmp", speaker.say(v, p), RATE, format="WAV", subtype="PCM_16")
        os.replace(name + ".tmp", name)
    if parts > 1:
        return

    voices = defaultdict(list)
    for v, p in lines:
        voices[v].append(p)
    groups, index = [], []
    for v, phrases in sorted(voices.items()):
        for i in range(0, len(phrases), GROUP):
            at, sound = 0, []
            for p in phrases[i:i + GROUP]:
                x = sf.read(path(v, p), dtype="float32")[0]
                index.append(f"{len(groups)} {at} {len(x)} {v} {p}")
                gap = np.zeros(RATE // 50, dtype=np.float32)
                sound += [x, gap]
                at += len(x) + len(gap)
            ogg = io.BytesIO()
            sf.write(ogg, np.concatenate(sound), RATE, format="OGG", subtype="VORBIS")
            groups.append(ogg.getvalue())
    head = "\n".join([f"{len(groups)} {len(index)}", *(str(len(g)) for g in groups), *index]) + "\n\n"
    with open(o.out, "wb") as f:
        f.write(head.encode() + b"".join(groups))
    print(f"{len(index)} phrases, {os.path.getsize(o.out) / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
