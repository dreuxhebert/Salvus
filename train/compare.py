"""The AI against the fixed rules, on flights it has never seen.   python compare.py [run] [--flights 2000]"""
import argparse
from pathlib import Path

import numpy as np
import torch

import pilot as P
import salvus
from salvus import RESULT

COL = {name: i for i, name in enumerate(RESULT)}


def fly(pilot, flights, first=salvus.TEST_SEEDS, trouble=0.8, device="cpu", threads=0):
    """Every seed once, always the action the AI likes best. Rows in the order of the seeds."""
    fleet = salvus.Fleet(flights, seed=first, trouble=trouble, threads=threads)
    seen, _ = fleet.reset()
    rows = np.full((flights, len(RESULT)), np.nan)
    with torch.no_grad():
        while np.isnan(rows[:, 0]).any():
            step = fleet.step(pilot(torch.from_numpy(seen).to(device)).cpu().numpy())
            seen = step.seen
            for row in step.results:
                i = int(row[0]) - first
                if i < flights:
                    rows[i] = row
    return rows


def line(name, ai, rules):
    f = lambda r: f"{r[:, COL['landed']].mean():6.0%} {r[:, COL['score']].mean():6.1f}"
    return f"{name:<22}{len(ai):>7}   {f(ai)}    {f(rules)}"


def table(ai, rules):
    broken = ai[:, COL["broken"]].astype(int)
    out = [f"{'':<22}{'':>7}   {'AI':^13}    {'fixed rules':^13}", f"{'':<22}{'flights':>7}   {'lands':>6} {'score':>6}    {'lands':>6} {'score':>6}"]
    out += [line("all", ai, rules), line("nothing broken", ai[broken == 0], rules[broken == 0]), line("something broken", ai[broken > 0], rules[broken > 0])]
    for bit, name in enumerate(salvus.FAULTS):
        has = broken >> bit & 1 == 1
        if has.any():
            out.append(line("  " + name, ai[has], rules[has]))
    return "\n".join(out)


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("run", nargs="?", default="first")
    a.add_argument("--flights", type=int, default=2000)
    a.add_argument("--file", default="best.pt", help="best.pt or latest.pt")
    a = a.parse_args()
    device = "cuda" if torch.cuda.is_available() else "cpu"
    who, saved = P.load(Path(__file__).parent / "runs" / a.run / a.file, device)
    # Other seeds than the ones training picks its best by, so that luck there does not count here
    first = salvus.TEST_SEEDS + 1_000_000
    print(f"After {saved['decisions'] / 1e6:.0f} million decisions\n")
    print(table(fly(who, a.flights, first, device=device), salvus.rules(first, a.flights)))
