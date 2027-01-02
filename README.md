# Salvus

**A 3D rocket simulator where something goes wrong on every flight. The goal is to train an AI to get the crew home.**

![Liftoff, the climb, a hit in orbit, and the first alarm in the cockpit](docs/salvus.gif)

A rocket takes four people to a space station. Somewhere on the way, a piece of debris a few millimetres wide goes through it. It might hit a fuel tank, a computer, the heat shield or nothing important. The crew isn't told what broke. They only have gauges and alarms, and some of those can be wrong.

Keep going, turn back, or give up the ship and save the people? Right now a crew with hand-written rules decides. **The AI isn't trained yet. That's the last step**, and everything here is being built for it.

*Salvus* is Latin for safe, unharmed.

[**Download for Windows, Mac or Linux**](https://github.com/dreuxhebert/Salvus/releases/latest) · [Manual](docs/manual.md) · [How real is it?](docs/physics.md)

## What works today

- **A full mission.** Launch, catch up with the station, dock, unload, come home and land. Watch the crew do it, or take the controls yourself.
- **Damage that matters.** Every hit is different, and leaks, fires and dead engines change how the rocket flies.
- **A working cockpit.** Sit in any of the four seats and use the screens and switches with your mouse.
- **A rocket builder.** Pick the parts, metals and wall thickness, then launch it. If a wall is too weak, the rocket breaks there and you see why.

![Building a rocket in the hall](docs/builder.jpg)

![The pilot's seat, seconds after the first alarm](docs/cockpit.jpg)

## How real is it?

One of the tests flies the first stage of Apollo 11 with its real weights and fuel flow:

| | NASA, 1969 | Salvus |
| --- | --- | --- |
| Speed when the first stage shuts down | 2,764 m/s | 2,769 m/s |
| Height at that moment | 66.1 km | 66.1 km |
| Hardest push on the crew | 3.94 g | 3.91 g |

Not everything is that close. The builder's weights for a rocket stage are usually within about 10%, and up to 25% off at worst. Getting hit on every flight isn't realistic either, but it's the point. [The physics page](docs/physics.md) lists what has a source, what is a guess and what is missing.

## What's next

1. **Fly your own rocket.** Rockets from the builder only do test flights so far. The plan is to take them on missions with a crew.
2. **More missions.** The station flight is the finished one. Older missions, and trips to the Moon and Mars, are in the code but grayed out in the menu until they are just as good.
3. **The AI.** Its first job is ready to train: [landing a damaged booster](train/README.md). Later it takes over the crew's flights. It gets the same gauges the crew has and never sees what actually broke. It has to beat the hand-written crew, which in 100 flights lost nobody, brought 91 ships home and delivered all the supplies in 72.

## Download

Get the file for your system from the [latest release](https://github.com/dreuxhebert/Salvus/releases/latest), unzip it and run `salvus`. Press Esc for the menu and F1 for the keys.

The program isn't signed, so your computer will warn you the first time:

- **Windows:** click **More info**, then **Run anyway**.
- **Mac** (Apple silicon only): try to open it once, then go to System Settings, Privacy & Security, and click **Open Anyway**.

If it runs slowly, press G and pick a lower quality.

<details>
<summary>Build it yourself</summary>

You need [CMake](https://cmake.org/download/) 3.20 or newer, Git and a C++20 compiler. On Linux, first run `sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`.

```
git clone https://github.com/dreuxhebert/Salvus.git
cd Salvus
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Then run `build/bin/salvus`, or `build\bin\salvus.exe` on Windows.

</details>

## The code

It's written in C++20. The simulation in `core/` uses only the standard library and runs without graphics, so it can fly thousands of times faster than real time. That's what the AI will train on. The 3D part in `app/` uses [raylib](https://www.raylib.com) and custom shaders. Python flies it through [`train/`](train/README.md), where the AI learns. The [manual](docs/manual.md) covers every key, the command line, recording clips and how the code is laid out.

## Credits

Salvus is fictional and not connected to any company or space agency. The radio voices are computer generated with [Supertonic 3](app/assets/voices/CREDITS.md). Planet maps are by [Solar System Scope](app/assets/worlds/CREDITS.md) (CC BY 4.0), and the font is [Rajdhani](app/assets/Rajdhani-OFL.txt).
