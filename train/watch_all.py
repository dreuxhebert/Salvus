"""Watch it learn: a hundred attempts at once, from the first save to the newest, in 3D.

    python watch_all.py                      run called "first"
    python watch_all.py --rockets 50         fewer at once, for a slower computer
    python watch_all.py --from 0             the whole way down from 65 km
    python watch_all.py --video clip         a folder of pictures for a video, instead of a window

Every save flies the same landings, and training never sees them. It works while training runs, but slows it down meanwhile.
"""
import argparse
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
import torch

import salvus
from pilot import Pilot
from salvus import RESULT

HERE = Path(__file__).resolve().parent
SCORE, LANDED, TIME, BEGAN, OFF, DOWN = (RESULT.index(k) for k in ("score", "landed", "time", "from_height", "off", "down"))


def saves(folder, count):
    """The first, the newest, and others spread evenly between them."""
    found = sorted((folder / "history").glob("*.pt"))
    latest = folder / "latest.pt"
    if latest.exists() and (not found or torch.load(latest, map_location="cpu", weights_only=True)["decisions"] > int(found[-1].stem)):
        found.append(latest)
    if not found:
        raise SystemExit(f"Nothing saved in {folder} yet. Start train.py first.")
    picks = np.unique(np.linspace(0, len(found) - 1, min(max(count, 1), len(found))).round().astype(int))
    return [found[i] for i in picks]


def load(path):
    s = torch.load(path, map_location="cpu", weights_only=True)
    if s["version"] != salvus.VERSION:
        raise SystemExit(f"{path} was trained with another version of the simulation ({s['version']}, now {salvus.VERSION}).")
    pilot = Pilot(s["width"])
    pilot.load_state_dict({k: v.float() for k, v in (s["actor"] if "actor" in s else s["pilot"]).items()}, strict=False)
    return pilot, s


def record(show, pilot, steady, seed):
    """Flies all of them to the end. Pictures: moments x flights x numbers."""
    show.restart()
    chance, pictures, left = torch.Generator().manual_seed(seed), [], show.n
    seen, now = show.look()
    pictures.append(now)
    with torch.no_grad():
        while left:
            odds = pilot.choose(torch.from_numpy(seen))
            action = odds.mean if steady else odds.mean + odds.stddev * torch.randn(odds.mean.shape, generator=chance)
            left = show.act(action.numpy())
            seen, now = show.look()
            pictures.append(now)
    return np.stack(pictures), show.results()


def viewer():
    """The 3D program: next to this file in the download, or where the build puts it."""
    name = "salvus.exe" if sys.platform == "win32" else "salvus"
    return next((p for p in (HERE / name, HERE.parent / "build" / "bin" / name, HERE.parent / name) if p.is_file()), None)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("run", nargs="?", default="first")
    a.add_argument("--rockets", type=int, default=100, help="how many fly at once")
    a.add_argument("--saves", type=int, default=12, help="how many points in its training to show")
    a.add_argument("--from", type=float, default=2000, dest="height", help="metres above the ground where the AI takes over, 0 = from the top")
    a.add_argument("--steady", action="store_true", help="always its favourite choice, without the trying out it does while training")
    a.add_argument("--healthy", action="store_true", help="nothing broken")
    a.add_argument("--threads", type=int, default=2)
    a.add_argument("--video", help="folder for a smooth recording, picture by picture")
    a.add_argument("--no-window", action="store_true", help="only write the file")
    a = a.parse_args()
    if not 1 <= a.rockets <= 400:
        raise SystemExit("--rockets goes from 1 to 400.")
    torch.set_num_threads(max(1, a.threads))
    folder = HERE / "runs" / a.run
    chosen = saves(folder, a.saves)
    print(f"Getting {a.rockets} landings ready...", flush=True)
    show = salvus.Show(a.rockets, salvus.TEST_SEEDS + 3_000_000, a.height, 0.0 if a.healthy else 0.8, a.threads)
    out = folder / "attempts.flights"
    with open(out.with_suffix(".tmp"), "wb") as f:
        f.write(b"SALVUS-ATTEMPTS1")
        f.write(struct.pack("<iiif", len(chosen), a.rockets, show.PICTURE, 1 / salvus.DECISIONS_PER_SECOND))
        for i, path in enumerate(chosen):
            pilot, s = load(path)
            pictures, r = record(show, pilot, a.steady, i)
            print(f"  after {s['decisions'] / 1e6:7.1f} M decisions: {int(r[:, LANDED].sum()):3d} of {a.rockets} land", flush=True)
            f.write(struct.pack("<dddi", s["decisions"], s["flown"], s["seconds"], len(pictures)))
            f.write(np.stack([r[:, TIME] - r[:, BEGAN], r[:, SCORE], r[:, LANDED], r[:, OFF], r[:, DOWN]], 1).astype("<f4").tobytes())
            f.write(pictures.astype("<f4").tobytes())
    out.with_suffix(".tmp").replace(out)
    print(f"Saved {out}")
    if a.no_window:
        return
    program = viewer()
    if not program:
        raise SystemExit("The 3D program is not here. Open the file with it:  salvus --attempts " + str(out))
    extra = ["--record", a.video, "--size", "1920", "1080"] if a.video else []
    subprocess.run([str(program), "--attempts", str(out), *extra])


if __name__ == "__main__":
    main()
