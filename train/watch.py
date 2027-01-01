"""One flight of the AI, as a log.   python watch.py [run] [--seed 7]"""
import argparse
from pathlib import Path

import torch

import pilot as P
import salvus

a = argparse.ArgumentParser(description=__doc__)
a.add_argument("run", nargs="?", default="first")
a.add_argument("--seed", type=int, default=1)
a.add_argument("--file", default="best.pt")
a = a.parse_args()
who, _ = P.load(Path(__file__).parent / "runs" / a.run / a.file)
flight = salvus.Landing(salvus.TEST_SEEDS + 2_000_000 + a.seed)
last = -10.0
while not flight.over:
    with torch.no_grad():
        flight.act(who(torch.from_numpy(flight.observe())[None])[0].numpy())
    s = flight.state()
    for text in flight.news():
        print(f"{s['time']:6.1f} s  * {text}")
    if s["time"] - last > (3 if s["height"] > 1500 else 1) and not flight.over:
        last = s["time"]
        print(f"{s['time']:6.1f} s  {s['height']:7.0f} m up, falls {-s['v_up']:6.1f} m/s, {(s['east'] ** 2 + s['south'] ** 2) ** 0.5:6.0f} m from the pad, "
              f"leans {s['lean']:4.1f} deg, {s['burning']:.0f} engines on, {s['fuel'] / 1000:4.1f} t fuel")
r = flight.result()
print(f"\n{'It stands' if r['landed'] else 'Lost'}. Score {r['score']:.0f} of 100.")
