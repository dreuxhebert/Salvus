"""Salvus for Python: flies the C++ simulation from NumPy arrays.

    from salvus import Fleet
    fleet = Fleet(1024)                        # 1024 booster landings at once, on every core
    seen, truth = fleet.reset()
    step = fleet.step(actions)                 # actions: 1024 x 3 numbers from -1 to 1

`seen` is what the gauges show, and all the AI may fly by. `truth` is what is really broken: only for judging
flights while training. Needs salvus_python.dll (.so on Linux and Mac) next to this file.
"""
import ctypes as C
import sys
from pathlib import Path
from typing import NamedTuple

import numpy as np

_path = Path(__file__).resolve().parent / ("salvus_python.dll" if sys.platform == "win32" else "salvus_python.so")
if not _path.exists():
    raise ImportError(f"{_path.name} is missing. Download it with the training package, or build it: see train/README.md")
_lib = C.CDLL(str(_path))

_p, _i, _u, _d = C.c_void_p, C.c_int, C.c_uint64, C.c_double


def _array(kind):
    return np.ctypeslib.ndpointer(kind, flags="C_CONTIGUOUS")


_f32, _f64, _u8 = _array(np.float32), _array(np.float64), _array(np.uint8)
for _name, _back, _takes in [
    ("salvus_version", _i, []), ("salvus_sizes", None, [_array(np.int32)]),
    ("fleet_make", _p, [_i, _i, _u, _d]), ("fleet_free", None, [_p]), ("fleet_threads", _i, [_p]),
    ("fleet_practice", None, [_p, _d, _d, _d, _d]), ("fleet_reset", None, [_p, _f32, _f32]),
    ("fleet_step", None, [_p, _f32, _f32, _f32, _f32, _u8, _f64]), ("rules_fly", None, [_u, _i, _i, _d, _f64]),
    ("landing_make", _p, [_u, _d]), ("landing_free", None, [_p]), ("landing_act", _i, [_p, _f32]),
    ("landing_observe", None, [_p, _f32]), ("landing_result", None, [_p, _f64]), ("landing_state", None, [_p, _f64]),
    ("landing_story", _i, [_p, _i, C.c_char_p, _i]),
    ("show_make", _p, [_i, _i, _u, _d, _d]), ("show_free", None, [_p]), ("show_picture", _i, []), ("show_restart", None, [_p]),
    ("show_look", None, [_p, _f32, _f32]), ("show_act", _i, [_p, _f32]), ("show_results", None, [_p, _f64]),
    ("sim_make", _p, [C.c_char_p, _u, _i]), ("sim_free", None, [_p]), ("sim_step", _i, [_p, _i, _i]),
    ("sim_observe", None, [_p, _f32]), ("sim_command", None, [_p, _i, _f64, C.c_uint]), ("sim_outcome", None, [_p, _f64]),
]:
    _f = getattr(_lib, _name)
    _f.restype, _f.argtypes = _back, _takes

VERSION = _lib.salvus_version()
_sizes = np.zeros(5, np.int32)
_lib.salvus_sizes(_sizes)
SEEN, TRUTH, ACTIONS, _RESULT, SIM_SEEN = (int(x) for x in _sizes)

RESULT = ["seed", "score", "landed", "standing", "on_target", "soft", "reusable", "crash",
          "down", "slide", "off", "time", "broken", "from_height"]
FAULTS = ["hit by a rock", "hit by debris", "engines dead", "engine explosion", "tank leak", "fire", "steering jam",
          "fin damage", "stuck thruster", "stages stuck", "heat shield", "cabin leak", "parachute", "leg damage", "computer"]
DECISIONS_PER_SECOND = 5
TEST_SEEDS = 1_000_000_000_000        # flights from here on are never trained on


class Step(NamedTuple):
    seen: np.ndarray
    truth: np.ndarray
    reward: np.ndarray
    done: np.ndarray
    results: np.ndarray               # one row for each flight that just ended, columns as in RESULT


class Fleet:
    """Many landings at once. A flight that ends is replaced by a new one with the next seed."""

    def __init__(self, flights, seed=1, trouble=0.8, threads=0):
        self.n = flights
        self._h = _lib.fleet_make(flights, threads, seed, trouble)
        if not self._h:
            raise ValueError("a fleet needs at least one flight")
        self.threads = _lib.fleet_threads(self._h)

    def practice(self, share, low=300.0, high=20000.0, gamma=0.998):
        """Let the rules fly `share` of the flights down to a height between low and high before the AI takes over."""
        _lib.fleet_practice(self._h, share, low, high, gamma)

    def reset(self):
        seen, truth = np.empty((self.n, SEEN), np.float32), np.empty((self.n, TRUTH), np.float32)
        _lib.fleet_reset(self._h, seen, truth)
        return seen, truth

    def step(self, actions):
        actions = np.ascontiguousarray(actions, np.float32)
        if actions.shape != (self.n, ACTIONS):
            raise ValueError(f"actions must be {self.n} x {ACTIONS}, not {actions.shape}")
        seen, truth = np.empty((self.n, SEEN), np.float32), np.empty((self.n, TRUTH), np.float32)
        reward, done, results = np.empty(self.n, np.float32), np.empty(self.n, np.uint8), np.empty((self.n, _RESULT))
        _lib.fleet_step(self._h, actions, seen, truth, reward, done, results)
        done = done.astype(bool)
        return Step(seen, truth, reward, done, results[done])

    def __del__(self):
        if getattr(self, "_h", None):
            _lib.fleet_free(self._h)
            self._h = None


def rules(first_seed, flights, trouble=0.8, threads=0):
    """The fixed rules fly these seeds. One row for each, columns as in RESULT."""
    out = np.empty((flights, _RESULT))
    _lib.rules_fly(first_seed, flights, threads, trouble, out)
    return out


class Landing:
    """One landing, to look at closely."""

    def __init__(self, seed, trouble=0.8):
        self._h, self._told, self.over = _lib.landing_make(seed, trouble), 0, False

    def observe(self):
        out = np.empty(SEEN, np.float32)
        _lib.landing_observe(self._h, out)
        return out

    def act(self, action):
        self.over = bool(_lib.landing_act(self._h, np.ascontiguousarray(action, np.float32).reshape(ACTIONS)))
        return self.over

    def state(self):
        out = np.empty(11)
        _lib.landing_state(self._h, out)
        return dict(zip(["time", "height", "east", "south", "v_east", "v_up", "v_south", "lean", "fuel", "burning", "engines"], out.tolist()))

    def news(self):
        text = C.create_string_buffer(4096)
        self._told = _lib.landing_story(self._h, self._told, text, len(text))
        return [line for line in text.value.decode().split("\n") if line]

    def result(self):
        out = np.empty(_RESULT)
        _lib.landing_result(self._h, out)
        return dict(zip(RESULT, out.tolist()))

    def __del__(self):
        if getattr(self, "_h", None):
            _lib.landing_free(self._h)
            self._h = None


class Show:
    """The same landings again and again, for one save of the AI after the other. With what a picture of each needs."""

    PICTURE = _lib.show_picture()

    def __init__(self, flights, first, height=0.0, trouble=0.8, threads=0):
        self.n, self._h = flights, _lib.show_make(flights, threads, first, trouble, height)
        if not self._h:
            raise ValueError("a show needs at least one flight")

    def restart(self):
        _lib.show_restart(self._h)

    def look(self):
        seen, pictures = np.empty((self.n, SEEN), np.float32), np.empty((self.n, self.PICTURE), np.float32)
        _lib.show_look(self._h, seen, pictures)
        return seen, pictures

    def act(self, actions):
        """Returns how many are still in the air."""
        return _lib.show_act(self._h, np.ascontiguousarray(actions, np.float32).reshape(self.n, ACTIONS))

    def results(self):
        """Columns as in RESULT, but `from_height` is the time the AI took over."""
        out = np.empty((self.n, _RESULT))
        _lib.show_results(self._h, out)
        return out

    def __del__(self):
        if getattr(self, "_h", None):
            _lib.show_free(self._h)
            self._h = None


class Mission:
    """One flight of any other mission ("station", "meteor-ascent", "random" ...), flown with the same commands as the
    built-in pilot."""

    BITS = ["main", "landing", "escape", "split_stage", "free_capsule", "small_chutes", "big_chutes", "legs", "dump_fuel", "shut_stuck_thrusters"]

    def __init__(self, scenario="station", seed=1, vary=False):
        self._h, self.over = _lib.sim_make(scenario.encode(), seed, int(vary)), False
        if not self._h:
            raise ValueError(f"no mission called {scenario!r}")

    def observe(self):
        out = np.empty(SIM_SEEN, np.float32)
        _lib.sim_observe(self._h, out)
        return out

    def command(self, thrust=0.0, nose=(0, 1, 0), belly=(0, 0, 1), turn=0.35, shove=(0, 0, 0), capsule=False, **switches):
        """thrust in newton, directions in the simulation's own axes, which do not turn with the planet."""
        unknown = set(switches) - set(self.BITS)
        if unknown:
            raise ValueError(f"no switch called {sorted(unknown)}")
        switches = {"main": True, **switches}
        bits = sum(1 << i for i, name in enumerate(self.BITS) if switches.get(name))
        _lib.sim_command(self._h, int(capsule), np.array([thrust, *nose, *belly, turn, *shove], np.float64), bits)

    def step(self, steps=10, rules=False):
        """Steps of 0.02 s. With rules=True the built-in pilot flies."""
        self.over = bool(_lib.sim_step(self._h, steps, int(rules)))
        return self.over

    def outcome(self):
        out = np.empty(6)
        _lib.sim_outcome(self._h, out)
        return dict(zip(["time", "finished", "score", "crew_health", "crew", "ship"], out.tolist()))

    def __del__(self):
        if getattr(self, "_h", None):
            _lib.sim_free(self._h)
            self._h = None
