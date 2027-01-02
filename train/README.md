# Training the AI

The first job: land a booster that may be broken. It falls back to the base engines first, from about 65 km up at 4,000 km/h. It steers with four fins, cold gas and its nine engines. It cannot hover: nearly empty, even one engine at its lowest setting pushes harder than the booster weighs. So it has to light the right engines at the right moment and reach zero speed at zero height.

## On Windows

1. Download `salvus-training-windows.zip` from the [releases](https://github.com/dreuxhebert/Salvus/releases/latest) and unzip it. No compiler needed.
2. Open a terminal in that folder and run `.\setup.bat`. It installs PyTorch (about 2.5 GB), checks the simulation and measures how fast this PC trains. The graphics card has to be an RTX 20 or newer with a driver of version 580 or newer. If it can't be used, setup says so and stops.
3. Run `.\train.bat`. Ctrl+C saves and stops, and the same command goes on from there. `.\train.bat --hours 6` stops by itself.

On Linux or Mac, build the library first, then run the scripts with any Python that has `numpy` and `torch`:

```
cmake -S . -B build -DSALVUS_BUILD_APP=OFF -DSALVUS_BUILD_TESTS=OFF
cmake --build build --config Release --parallel
```

## Watch it learn

`.\watch_all.bat` shows a hundred attempts at once in 3D, from its very first tries to its newest save. Everybody flies the last 2 km, and every save gets the same hundred landings, which training never uses.

It also works while training runs, but slows it down meanwhile. Saves from before this version only have the newest state to show.

| Key | |
| --- | --- |
| Left, right | The save before, the next save. Or click a bar |
| 1, 2, 3 | From around, from the ground, riding along with the best one |
| Mouse | Drag to look around, scroll to zoom |
| Space, comma, period | Pause, slower, faster |
| H, C | Hide the numbers, cinema bars |

| Option | |
| --- | --- |
| `--saves 6` | Fewer points in its training, for a shorter video |
| `--rockets 50` | Fewer at once, for a slower computer |
| `--from 0` | The whole way down from 65 km, well over a minute for each save |
| `--steady` | Without the trying out it does while training, so it lands more often |
| `--video clip` | Writes every picture to the folder `clip`, smooth on any computer. Turn them into a video with `ffmpeg -framerate 60 -i clip/frame_%05d.png -i clip/sound.wav -pix_fmt yuv420p clip.mp4` |

## What counts as a good flight

| Points | For |
| --- | --- |
| 50 | It stands on its legs |
| up to 25 | Close to the middle of the pad: all of them within 10 m, about 9 at 70 m |
| up to 15 | Touching down softly: all of them at 2 m/s or less, none at 6 |
| 10 | Good enough to fly again: hull and legs in good shape |
| up to 20 | A crash instead: the slower and the closer to the pad, the more |

Nothing for saving fuel and nothing for being quick, so the AI has no reason to trade safety for either. While it learns it also gets small hints for getting closer, slower and straighter. They cancel out over a whole flight, so they cannot teach it to want anything else.

## What is different on every flight

Height, speed and direction it arrives with, 17 to 30 t of fuel left, wind and gusts, and 40 numbers nobody can look up, such as how long an engine takes to start (`core/src/guesses.cpp`). Without steering it would miss the pad by up to 2.5 km.

Four flights in five have one or two faults, a third of them from the start: dead engines, an engine that blows up, leaks, fire, jammed steering, a stuck or torn fin, a stuck thruster, bent legs, a hit by a rock.

## What the AI sees and does

It decides five times a second where to lean and how hard to push. The flight computer does the rest: it picks engines, swings them, moves the fins, puts out the legs and uses the fire bottle.

It sees gauges only. An engine that died while it was off looks fine until it does not start, and bent legs look fine until the landing. What is really broken is shown only to the part that judges flights during training (`truth` in `salvus.py`), which never flies.

Of 128 input numbers, 11 describe the rocket itself and 18 are still empty. They are the same on every flight for now, and leave room for training on other rockets later.

## What to expect

It starts with about the last kilometre, after the fixed rules have flown down to there. Once it lands 45 % of those, it takes over from higher up, step by step to the full 65 km. So the lines "lands 30 % from up to 1.0 km" climb first, and the score on whole flights, which is what the tests measure, stays at 0 for a long time. That is normal. Leave the computer alone meanwhile: other heavy programs slow the simulation down a lot.

## The scripts

| | |
| --- | --- |
| `train.py` | Trains. Everything goes to `runs/first/`: `best.pt`, `latest.pt` and `progress.csv`. Use `--run name` for another try. What it could do along the way stays in `history/`, for looking back at it later |
| `compare.py` | The best AI against the fixed rules on 2,000 flights neither has seen, split by what was broken |
| `watch_all.py` | Many attempts at once in 3D, from the first save to the newest |
| `watch.py --seed 7` | One flight as a log |
| `speed.py` | How fast this computer trains |
| `test_python.py` | Checks that Python and the simulation agree |

To beat: the fixed rules in `LandingPilot` (`core/src/landing.cpp`). `salvus_cli landing --batch 1000` flies them.
