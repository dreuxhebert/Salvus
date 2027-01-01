"""python test_python.py      checks the connection between Python and the simulation"""
import subprocess
import sys

import numpy as np

import salvus


def test_same_flights_on_any_number_of_cores():
    runs = []
    for threads in (1, 4):
        fleet = salvus.Fleet(32, seed=5, threads=threads)
        fleet.practice(0.5, 200, 3000)
        seen, truth = fleet.reset()
        random, all_ = np.random.default_rng(1), [seen]
        for _ in range(150):
            step = fleet.step(random.uniform(-1, 1, (32, 3)).astype(np.float32))
            all_ += [step.seen, step.truth, step.reward[:, None], step.results]
        runs.append(all_)
    for a, b in zip(*runs):
        assert np.array_equal(a, b)


def test_python_flies_like_cpp(cli):
    """The rules from Python and from the command line program land the same flights."""
    rows = salvus.rules(1, 60)
    out = subprocess.run([cli, "landing", "--batch", "60", "--verbose"], capture_output=True, text=True, check=True).stdout
    lines = [l.split() for l in out.splitlines() if l.startswith("seed")]
    assert len(lines) == 60
    for row, words in zip(rows, lines):
        assert abs(row[1] - float(words[2])) < 0.06 and (words[3] == "stands") == bool(row[2])


def test_single_flight_equals_fleet():
    fleet = salvus.Fleet(1, seed=9)
    one, (seen, _) = salvus.Landing(9), fleet.reset()
    random, over = np.random.default_rng(2), False
    while not over:
        assert np.array_equal(seen[0], one.observe())
        action = random.uniform(-1, 1, 3).astype(np.float32)
        step = fleet.step(action[None])
        seen, over = step.seen, one.act(action)
        assert over == step.done[0]
    assert step.results[0, 1] == one.result()["score"]


def test_hints_cancel_out():
    """All rewards of a flight together are its score plus how it began, whatever happened in between."""
    fleet = salvus.Fleet(16, seed=100)
    fleet.practice(0, gamma=1.0)
    fleet.reset()
    first = None
    for push in (-1.0, 0.0):
        fleet = salvus.Fleet(16, seed=100)
        fleet.practice(0, gamma=1.0)
        fleet.reset()
        total, score = np.zeros(16), np.full(16, np.nan)
        while np.isnan(score).any():
            step = fleet.step(np.tile(np.float32([0, 0, push]), (16, 1)))
            total += np.where(np.isnan(score), step.reward, 0)
            score[step.done & np.isnan(score)] = step.results[np.isnan(score[step.done]), 1]
        start = total - score / 100
        assert first is None or np.allclose(start, first, atol=1e-4)
        first = start


def test_other_missions():
    flight = salvus.Mission("meteor-ascent", seed=3)
    assert flight.observe().shape == (salvus.SIM_SEEN,)
    flight.command(thrust=0)
    flight.step(10)
    while not flight.step(500, rules=True):
        pass
    assert flight.outcome()["finished"] == 1 and flight.outcome()["crew_health"] > 0


if __name__ == "__main__":
    cli = sys.argv[1] if len(sys.argv) > 1 else None
    for name, test in list(globals().items()):
        if not name.startswith("test_"):
            continue
        if "cli" in test.__code__.co_varnames[:test.__code__.co_argcount]:
            if cli:
                test(cli)
            else:
                print("skipped ", name, "(give it the path of salvus_cli)")
                continue
        else:
            test()
        print("ok      ", name)
