"""Trains the AI to land a damaged booster. Start it again to go on where it stopped.

    python train.py                    run called "first"
    python train.py --hours 6          stops by itself
    Ctrl+C                             saves and stops

It saves every few minutes. The method is PPO: fly, see which choices ended better than expected, make those a
little more likely, repeat.
"""
import argparse
import csv
import json
import os
import time
from pathlib import Path

import numpy as np
import torch

import card
import compare
import salvus
from pilot import Pilot
from salvus import RESULT

LANDED, SCORE, FROM = (RESULT.index(k) for k in ("landed", "score", "from_height"))


def arguments():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--run", default="first", help="name of the folder in runs/")
    a.add_argument("--hours", type=float, default=0, help="stop after this long, 0 = never")
    a.add_argument("--decisions", type=float, default=0, help="stop after this many, 0 = never")
    a.add_argument("--flights", type=int, default=2048, help="how many fly at once")
    a.add_argument("--steps", type=int, default=64, help="decisions of each flight between two rounds of learning")
    a.add_argument("--width", type=int, default=256, help="size of the networks. 64 for a try without a graphics card")
    a.add_argument("--threads", type=int, default=0, help="processor threads for the simulation, 0 = all")
    a.add_argument("--device", default="cuda" if torch.cuda.is_available() else "cpu")
    a.add_argument("--test-every", type=float, default=10, help="minutes between two tests against the rules")
    a.add_argument("--test-flights", type=int, default=1000)
    a.add_argument("--rate", type=float, default=3e-4, help="learning rate to start with")
    a.add_argument("--seed", type=int, default=1)
    return a.parse_args()


def save(path, state):
    """First beside it, then in its place: a power cut never leaves half a file."""
    temporary = path.with_suffix(".tmp")
    torch.save(state, temporary)
    os.replace(temporary, path)


def only_one(folder):
    """Two trainings in one folder would overwrite each other and share the processor. The system lets go of the lock by itself."""
    f = open(folder / "running.lock", "a+")
    try:
        if os.name == "nt":
            import msvcrt
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        raise SystemExit(f"'{folder.name}' is already training in another window. Stop that one first, or pick another --run name.")
    return f


class Trainer:
    GAMMA, LAMBDA, CLIP, EPOCHS, BATCHES = 0.998, 0.97, 0.2, 4, 8
    ENOUGH = 0.45                    # lands this share of the practice flights: on to higher ones. The rules land 75 % of whole flights
    KL = 0.012                       # how far one round may move the AI from what it was

    def __init__(self, a):
        self.a, self.folder = a, Path(__file__).resolve().parent / "runs" / a.run
        self.folder.mkdir(parents=True, exist_ok=True)
        torch.manual_seed(a.seed)
        if a.device == "cpu":
            torch.set_num_threads(a.threads or os.cpu_count() or 1)
        self.pilot = Pilot(a.width).to(a.device)
        self.adam = torch.optim.Adam(self.pilot.parameters(), lr=a.rate, eps=1e-5)
        self.decisions, self.flown, self.seconds, self.best, self.reach, self.tested = 0, 0, 0.0, -1.0, 1000.0, -1e9
        latest = self.folder / "latest.pt"
        if latest.exists():
            self.resume(latest)
        self.fleet = self.new_fleet()
        self.seen, self.truth = (torch.from_numpy(x).to(a.device) for x in self.fleet.reset())
        self.recent = []
        self.rules = None
        self.history = self.folder / "history"
        self.history.mkdir(exist_ok=True)
        kept = [int(f.stem) for f in self.history.glob("*.pt") if f.stem.isdigit()]
        self.keep_next = self.after(max(kept)) if kept else 0

    def new_fleet(self):
        # New flights on every start, never ones it has flown before
        fleet = salvus.Fleet(self.a.flights, seed=self.a.seed + self.flown, threads=self.a.threads)
        self.first_seed = self.a.seed + self.flown
        self.set_practice(fleet)
        return fleet

    def set_practice(self, fleet):
        # It starts with the last kilometre, after the rules have flown down to there. As it gets better it takes over
        # earlier, and more and more flights are its own from the top
        whole = 0.1 + 0.8 * np.log(self.reach / 1000) / np.log(60)
        fleet.practice(1 - whole, 150.0, self.reach, self.GAMMA)

    def resume(self, path):
        s = torch.load(path, map_location=self.a.device, weights_only=True)
        if s["version"] != salvus.VERSION:
            raise SystemExit(f"Run '{self.a.run}' belongs to another version of the simulation. Use --run with a new name.")
        if s["width"] != self.pilot.width:
            raise SystemExit(f"Run '{self.a.run}' uses --width {s['width']}.")
        self.pilot.load_state_dict(s["pilot"])
        self.adam.load_state_dict(s["adam"])
        self.decisions, self.flown, self.seconds, self.best, self.reach = s["decisions"], s["flown"], s["seconds"], s["best"], s["reach"]
        torch.set_rng_state(s["random"].cpu())
        if "random_gpu" in s and self.a.device.startswith("cuda"):
            torch.cuda.set_rng_state(s["random_gpu"].cpu())
        print(f"Going on with '{self.a.run}' after {self.decisions / 1e6:.1f} million decisions and {self.seconds / 3600:.1f} hours")

    def state(self):
        s = dict(version=salvus.VERSION, width=self.pilot.width, pilot=self.pilot.state_dict(), adam=self.adam.state_dict(),
                 decisions=self.decisions, flown=self.flown, seconds=self.seconds, best=self.best, reach=self.reach, random=torch.get_rng_state())
        if self.a.device.startswith("cuda"):
            s["random_gpu"] = torch.cuda.get_rng_state()
        return s

    @staticmethod
    def after(decisions):
        # Close together at first, when it changes fastest: about 50 saves for a whole night, 1 MB each
        return max(250_000, int(decisions * 1.2))

    def keep(self):
        """Puts aside what it can do by now. watch_all.py shows these next to each other."""
        if self.decisions < self.keep_next:
            return
        actor = {k: v.half() for k, v in self.pilot.state_dict().items() if not k.startswith("critic")}
        save(self.history / f"{self.decisions:013d}.pt", dict(version=salvus.VERSION, width=self.pilot.width, actor=actor,
             decisions=self.decisions, flown=self.flown, seconds=self.seconds, reach=self.reach))
        self.keep_next = self.after(self.decisions)

    def fly(self):
        """A stretch of every flight, with what the AI saw, did and got."""
        T, N, dev = self.a.steps, self.a.flights, self.a.device
        kept = dict(seen=torch.empty(T, N, salvus.SEEN, device=dev), truth=torch.empty(T, N, salvus.TRUTH, device=dev),
                    action=torch.empty(T, N, salvus.ACTIONS, device=dev), chance=torch.empty(T, N, device=dev),
                    value=torch.empty(T, N, device=dev))
        reward, done = np.empty((T, N), np.float32), np.empty((T, N), np.float32)
        for t in range(T):
            with torch.no_grad():
                odds = self.pilot.choose(self.seen)
                action = odds.sample()
                kept["seen"][t], kept["truth"][t], kept["action"][t] = self.seen, self.truth, action
                kept["chance"][t], kept["value"][t] = odds.log_prob(action).sum(-1), self.pilot.value(self.seen, self.truth)
            step = self.fleet.step(action.cpu().numpy())
            reward[t], done[t] = step.reward, step.done
            self.seen, self.truth = torch.from_numpy(step.seen).to(dev), torch.from_numpy(step.truth).to(dev)
            if len(step.results):
                self.recent.append(step.results)
                self.flown = max(self.flown, int(step.results[:, 0].max()) - self.a.seed + 1 + N)
        reward, going = torch.from_numpy(reward).to(dev), 1 - torch.from_numpy(done).to(dev)
        with torch.no_grad():
            after, gain = self.pilot.value(self.seen, self.truth), torch.zeros(N, device=dev)
        better = torch.empty(T, N, device=dev)
        for t in reversed(range(T)):
            surprise = reward[t] + self.GAMMA * after * going[t] - kept["value"][t]
            better[t] = gain = surprise + self.GAMMA * self.LAMBDA * going[t] * gain
            after = kept["value"][t]
        kept["better"], kept["worth"] = better, better + kept["value"]
        self.decisions += T * N
        return {k: v.flatten(0, 1) for k, v in kept.items()}

    def learn(self, d):
        size, moved = len(d["chance"]), []
        for _ in range(self.EPOCHS):
            for pick in torch.randperm(size, device=self.a.device).chunk(self.BATCHES):
                odds = self.pilot.choose(d["seen"][pick])
                change = odds.log_prob(d["action"][pick]).sum(-1) - d["chance"][pick]
                ratio, gain = change.exp(), d["better"][pick]
                gain = (gain - gain.mean()) / (gain.std() + 1e-6)
                actor = -torch.min(ratio * gain, ratio.clamp(1 - self.CLIP, 1 + self.CLIP) * gain).mean()
                critic = (self.pilot.value(d["seen"][pick], d["truth"][pick]) - d["worth"][pick]).pow(2).mean()
                loss = actor + critic - 0.001 * odds.entropy().sum(-1).mean()
                self.adam.zero_grad(set_to_none=True)
                loss.backward()
                torch.nn.utils.clip_grad_norm_(self.pilot.parameters(), 0.5)
                self.adam.step()
                moved.append(((ratio - 1) - change).mean().detach())
            if torch.stack(moved[-self.BATCHES:]).mean() > 2 * self.KL:
                break
        kl = float(torch.stack(moved[-self.BATCHES:]).mean())
        for group in self.adam.param_groups:
            group["lr"] = float(np.clip(group["lr"] * (1 / 1.3 if kl > 1.5 * self.KL else 1.3 if kl < self.KL / 1.5 else 1), 2e-5, 1e-3))
        return kl

    def practice(self):
        """How the last flights went, and whether it is time for harder ones."""
        rows = np.concatenate(self.recent) if self.recent else np.empty((0, len(RESULT)))
        self.recent = []
        low, whole = rows[rows[:, FROM] > 0], rows[rows[:, FROM] == 0]
        if len(low) >= 100 and low[:, LANDED].mean() > self.ENOUGH:
            self.reach = min(60000.0, self.reach * 1.1)
            self.set_practice(self.fleet)
        mean = lambda r, c: float(r[:, c].mean()) if len(r) else float("nan")
        return dict(flights=len(rows), low_lands=mean(low, LANDED), whole_lands=mean(whole, LANDED), whole_score=mean(whole, SCORE))

    def test(self):
        n = self.a.test_flights
        if self.rules is None:
            self.rules = salvus.rules(salvus.TEST_SEEDS, n, threads=self.a.threads)
        ai = compare.fly(self.pilot, n, device=self.a.device, threads=self.a.threads)
        score, lands = ai[:, SCORE].mean(), ai[:, LANDED].mean()
        if score > self.best:
            self.best = float(score)
            save(self.folder / "best.pt", self.state())
        print(f"   TEST on {n} new flights: lands {lands:.0%}, score {score:.1f}.  Rules: {self.rules[:, LANDED].mean():.0%}, {self.rules[:, SCORE].mean():.1f}.  Best so far {self.best:.1f}", flush=True)
        return dict(test_lands=float(lands), test_score=float(score))

    def log(self, row):
        path, names = self.folder / "progress.csv", ["hours", "decisions", "reach", "flights", "low_lands", "whole_lands", "whole_score", "per_second", "kl", "rate", "test_lands", "test_score"]
        new = not path.exists()
        with path.open("a", newline="") as f:
            w = csv.DictWriter(f, names, extrasaction="ignore")
            if new:
                w.writeheader()
            w.writerow(row)

    def run(self):
        lock = only_one(self.folder)     # held until the program ends
        a, began, before = self.a, time.time(), self.seconds
        print(f"{a.flights} flights at once, {self.fleet.threads} threads, learning on {a.device}. Ctrl+C saves and stops.", flush=True)
        (self.folder / "settings.json").write_text(json.dumps(vars(a), indent=1))
        told, mark, tested = time.time(), self.decisions, time.time()
        try:
            self.keep()                  # the very first one has learned nothing yet
            while not (a.hours and time.time() - began > a.hours * 3600) and not (a.decisions and self.decisions >= a.decisions):
                kl = self.learn(self.fly())
                self.seconds = before + time.time() - began
                self.keep()
                if time.time() - told < 30:
                    continue
                row = dict(self.practice(), hours=self.seconds / 3600, decisions=self.decisions, reach=self.reach, kl=kl,
                           rate=self.adam.param_groups[0]["lr"], per_second=(self.decisions - mark) / (time.time() - told))
                print(f"{row['hours']:6.2f} h  {self.decisions / 1e6:7.1f} M decisions ({row['per_second'] / 1000:.0f}k/s)  "
                      f"lands {row['low_lands']:4.0%} from up to {self.reach / 1000:.1f} km, {row['whole_lands']:4.0%} from the top (score {row['whole_score']:.0f})", flush=True)
                if time.time() - tested > a.test_every * 60:
                    row.update(self.test())
                    tested = time.time()
                self.log(row)
                save(self.folder / "latest.pt", self.state())
                told, mark = time.time(), self.decisions
        except KeyboardInterrupt:
            print("\nStopping.")
        self.seconds = before + time.time() - began
        save(self.folder / "latest.pt", self.state())
        self.log(dict(hours=self.seconds / 3600, decisions=self.decisions, reach=self.reach, **self.test()))
        save(self.folder / "latest.pt", self.state())
        print(f"Saved in {self.folder}. Start the same command again to go on.")


if __name__ == "__main__":
    a = arguments()
    if a.device.startswith("cuda") and (wrong := card.problem()):
        raise SystemExit(wrong)
    Trainer(a).run()
