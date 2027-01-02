"""How fast this computer trains. Takes about two minutes.   python speed.py"""
import os
import platform
import shutil
import sys
import time

import torch

import salvus
import train

print(f"Python {platform.python_version()}, PyTorch {torch.__version__}, {platform.processor() or platform.machine()}, {os.cpu_count()} threads")
print("Graphics card:", torch.cuda.get_device_name() if torch.cuda.is_available() else "none that PyTorch can use, so learning will be slow")

began = time.time()
rows = salvus.rules(salvus.TEST_SEEDS, 1000)
print(f"Simulation alone: {1000 / (time.time() - began):.0f} landings a second, {rows[:, 11].sum() / (time.time() - began):,.0f} times faster than real time")

sys.argv = ["speed.py", "--run", ".speed"]
best = (0, 0)
for flights in (1024, 2048, 4096):
    a = train.arguments()
    a.flights = flights
    t = train.Trainer(a)
    t.learn(t.fly())                       # the first round also warms everything up
    flying = learning = rounds = 0
    while flying + learning < 15:
        x = time.time()
        d = t.fly()
        y = time.time()
        t.learn(d)
        flying, learning, rounds = flying + y - x, learning + time.time() - y, rounds + 1
    speed = rounds * a.flights * a.steps / (flying + learning)
    best = max(best, (speed, flights))
    print(f"Training with {flights} flights at once: {speed:,.0f} decisions a second, {flying / (flying + learning):.0%} of the time flying")
    del t
    if (flying + learning) / rounds > 15:
        break                              # without a graphics card, more flights only take longer
shutil.rmtree(train.Path(train.__file__).parent / "runs" / ".speed", ignore_errors=True)
print(f"\nFastest here: --flights {best[1]}. 100 million decisions take about {1e8 / best[0] / 3600:.1f} hours.")
