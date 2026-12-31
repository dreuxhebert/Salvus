# Salvus manual

Everything the program can do: missions, keys, the rocket builder, recording and the command line. New here? Start with the [front page](../README.md).

A 3D rocket simulation written in C++. A crewed two-stage rocket launches from a pad on the coast and brings four people and two tonnes of supplies to a space station, and home again. Somewhere on the way, something smaller than a marble goes through it. Nobody on board knows what happened. They have gauges, alarms and checklists, any of which can be wrong, and have to find out what is broken and how to get home.

![Liftoff](launch.jpg)

## Get it running

**Download a build** from the [releases page](https://github.com/dreuxhebert/Salvus/releases/latest). Unzip it and run `salvus`. The [front page](../README.md#download) says what to do when Windows or a Mac warns about it.

**Or build it yourself.** You need [CMake](https://cmake.org/download/) 3.20 or newer, Git, and a C++20 compiler (Visual Studio 2022 with the C++ desktop tools, Xcode command line tools, or GCC/Clang).

```
git clone https://github.com/dreuxhebert/Salvus.git
cd Salvus
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Then run `build/bin/salvus` (`build\bin\salvus.exe` on Windows). The first build downloads raylib, so it takes a few minutes. Linux also needs `sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`.

It opens in borderless full screen on the home page. **Play** starts the supply flight to the space station, the one mission that is finished. **Build a rocket** opens the rocket builder. The other missions and the planets are gray until they are rebuilt the same way; they still start by name (`salvus meteor-ascent`). Esc during a flight pauses it and brings up the menu.

It lowers its own sharpness if your computer can't keep up. Press G to pick a graphics quality, or start with `salvus --quality low`.

![The home page](home.jpg)

## To the space station

The countdown is set to the second in which the base turns through the station's orbit. After that it goes the way real crew ships go:

1. **Launch** into a low orbit, and one to two hours down there. Lower is faster, so the gap closes by itself.
2. **Climb** in two steps, with burns worked out for this flight, to 400 m below the station.
3. **Round to the front**, half a metre a second, to 220 m before the docking port. Then straight in, with a stop at 20 m.
4. **Dock.** The port only catches a ship that comes at 3 to 12 cm/s, less than 10 cm off the line and less than 4 degrees crooked. Then ring, hooks, seal check, hatch.
5. **Unload** for five hours, wait until the base comes round under the orbit, test everything, undock, and land on the engines.

Nobody goes past a stop without a go, and there is no go when the gauges don't allow it. All in all it is 21 hours, and every quiet stretch can be hurried (F).

Some time after reaching orbit a grain of rock or old debris, a few millimetres across and seldom more than ten, hits at 6 to 35 km/s. It can come on the way there, at the port or on the way home. Where it goes in and what stands in its way are different on every flight: tanks, pipes, power, cooling, computers, sensors, thrusters, the heat shield, the cabin wall, the parachutes, the people. Sometimes it breaks nothing.

- **You know, they don't.** Watching from outside, you see the hit. On board there is a knock at most, then a gauge that moves, then an alarm. The cause is named only when the flight is over.
- **Gauges can lie.** Most readings have two sensors. A sensor can stick, drift or die, and an alarm can ring for nothing.
- **Every switch does something.** Pumps, valves, fuel cells, computers, thruster groups, single engines, suits, cabin air. Shut the wrong one and you live with it.
- **The crew has to choose.** Go on, turn back, come down early somewhere else, or stay on the station and give up the ship. A ship that can't be trusted to stop has no business near other people.
- **Thinking pays.** Over 100 flights each: ignoring the alarms loses the crew in 63, leaving in the capsule at once brings the ship home in 16, and coming down at once delivers all the supplies in 38. Judging from the gauges loses no crew, delivers in 72 and brings 91 ships home, with 7 more left safe at the station.

![Straight in](docking.jpg)

`salvus station --seed 49` flies the same luck every time, `--calm` flies without a hit, and `salvus_cli station --seed 49` prints what happened, the hidden parts too. First flight, once round the planet and home, still starts by name: `salvus orbit-strike`.

![The pilot's seat, seconds after the first alarm](cockpit.jpg)

## Build a rocket

A warehouse by the sea, people at work, a crane, and an empty stand. Pick parts, watch them come down and lock on, then press **Fly** and see whether it holds.

![Building in the hall](builder.jpg)

Two ways to work, and you can switch at any time:

- **Guided** goes step by step: cargo, an engine for space, its fuel, a place to split, engines and fuel for liftoff, the metal. It explains every choice, suggests how much, and warns once before you fly.
- **Free build** has no rules. It starts with nothing but the stand, and opens up as parts go on. Drag parts anywhere, bolt on twenty engines, leave out the fuel. Fly always works, and whatever happens, happens.

Click a part and a screen shows everything that could go there, with pictures, weight and push. Its settings are on the right: size, metal, how thick the wall is, how it is stiffened. A red Delete sits right beside the part. Drag a part off onto the shelf to take it away, or press a + to put something in between.

- **Anything can hang on the side.** Pick a part and press "Hang something beside it": a booster, a tank that feeds the engines, a single engine, a pod, or a copy of the part. Drag it up, down and around the hull. The panel on the left sets how many, the angles, the gap, the struts, and when it falls off. If it is uneven, the engines have to push against it, and too uneven tips over.
- **Any shape.** "Shape it by hand" puts blue points on the side of a part. Pull them. Weight, strength, room inside, drag and heat follow.
- **Open an engine.** Choose "Design your own" and open it: chamber, cooling channels, injector and pumps. A wall that gets too hot melts, and the window says why.
- **Real pieces.** Under Real are whole stages of the Saturn V, Atlas V, Delta IV and others, with the weight that was published for them. Change one, and its weight becomes our estimate.
- **Engines that do not fit** hang on brackets outside, and cost weight and drag.
- **Nothing is decided beforehand.** A test flight compares every wall with what it carries at that moment, 50 times a second. Where one gives way, the rocket comes apart there, and you read which part it was, what it had to carry and what it could take. If there is a crew, the escape engines try to save it.
- **Four ways to look at it.** Painted, bare metal, cut open, and coloured by how much strength each part has to spare.
- You can invent a material or an engine too. The rocket is then marked as using something made up.

![Everything that could go there](builder-parts.jpg)

![A test flight](testflight.jpg)

Drag beside the rocket to turn, wheel to zoom, right drag to look higher or lower. Ctrl Z takes anything back. **Sound on** at the top turns the sound of parts locking on off. In a test flight, V changes the view, F the speed, X colours the loads, R flies again and Esc goes back.

What is worked out and how well it fits real rockets is in [docs/physics.md](physics.md). Not in it yet: stages that land, and flying your own rocket on the missions with a crew.

A design is a small text file. **As text** in the builder copies it, and `salvus --build my-rocket.json` opens one. A script or an AI can use the same file without a window:

```
salvus_cli rocket small --print > my-rocket.json   # a ready-made design to change
salvus_cli rocket my-rocket.json --fly 10          # all numbers, every problem and ten test flights, as JSON
salvus_cli rockets --fly 1 < designs.txt           # many designs, one on each line, one line of JSON back for each
salvus_cli parts                                   # pieces of real rockets with their published weights and sources
```

## Controls

| Key | What it does |
| --- | --- |
| Esc | Pause and menu |
| M | Mission select |
| R | Fly this mission again, with new luck (the same luck if you started with `--seed`) |
| Space | Pause |
| , and . | Slow down, speed up time |
| F, or the button at the top right | Fast forward. Offered in slow moments, such as the parachute descent, and turns itself off when something happens |
| T | Skip the quiet parts automatically |
| 1 | Third person: drag to move all round the rocket, wheel to zoom, right drag to look higher or lower along it |
| 2 | Down the body: from the nose, over the heat shield tiles. Missing tiles show here |
| 3 | Up the body: from the bottom, along the whole rocket |
| 4 | Engines: on a fin, looking at the bells |
| 5 | Stage joint: inside, where the stages come apart |
| 6 | Flap and heat shield |
| 7, 8 | On the ground: long lens, launch pad. Near the station: its truss, its docking port |
| 9 | Cabin: inside with the crew. Press 9 again to move to the next of seven corners |
| K | Cockpit: look through the eyes of one of the crew, with every screen and switch in reach |
| J, K in the cockpit | Move to the seat on the left, on the right |
| 0 | Automatic: cuts between shots by itself. Drag or zoom to take over |
| V | Switch between your seat in the cockpit and third person |
| N | Free camera: WASD to move, Q and E for down and up, Shift for fast, Ctrl for slow, drag to look |
| Mouse drag, wheel | Work in every view: a fixed camera turns on its mount and zooms. Press its key again to put it back |
| B, - and = | Sound on or off, quieter, louder (or the slider under **Settings** in the menu) |
| L | Time of day: morning, day, sunset, twilight |
| G | Graphics quality: low, medium, high, ultra |
| C | Widescreen cinema bars |
| Tab | Follow the ship or the capsule |
| U, J | Older missions only, J not in the cockpit: throw a meteoroid at it, break something at random |
| Y | Take the controls, or give them back to the crew |
| H | Hide all text, for recording |
| P | Save a screenshot |
| F11 | Borderless full screen or window |
| F1 | Help |

Cameras 2 to 6 are bolted to the rocket. They stay with the part they sit on, so after the stages come apart camera 3 falls back to the sea with the booster. When that part is destroyed the picture breaks up and the view moves to the next part that has one. Once only the capsule is left, 3 and 5 look up at the parachutes.

### Flying it yourself

Mission select has a row that says who flies: the crew, or you. Salvus AI is shown there too, but it has not been trained yet. You can also press Y at any moment of a flight to take over or hand back.

| Key | What it does |
| --- | --- |
| W, S | Nose over, nose up |
| A, D | Nose left, right |
| Q, E | Roll |
| Shift, Ctrl | Throttle up, down. Near the station: thrusters ahead, back |
| Arrow keys | Thrusters: slide left, right, up, down |
| Z, X | Full power, engines off |
| Enter | Do the next step: light the engines, drop the booster, use the fire bottle, open parachutes. When it is too early it asks you to press again. On the station flight the engines are yours after the launch: no step lights or cuts them |
| Backspace | Send the crew off in the capsule |
| O | Let the computer steer, while you do the throttle and the decisions |
| I | Safety limits on or off. On, they hold the nose close to the airflow in thick air and the push under 4 g |

For the launch you don't need to know how to fly a rocket. The cross on the dial is where the nose points, the ring is where it should point, and the letters round it are the keys that move it there. The arrow beside the throttle shows the right power, and the box explains what is going on. The clock waits on the pad until you light the engines.

From orbit on you do. The panel shows how far, how fast and how crooked, and what the port accepts. Nothing slows you down but you, so tap and wait. You start in the commander's seat (V goes outside and back), and there is work to do all the way, see below. The nose cover, docking ring, hooks, seal check and hatch are switches there. If the ship is no longer fit to go home, Enter with the hatch open brings everybody over to the station.

![Flying it yourself](fly.jpg)

## Flying to other worlds

Pick Explore the planets on the home screen. You can land on the Moon and Mars and send out a rover and a drone. Venus, Mercury, Jupiter, Saturn, Uranus, Neptune and the Sun are fly-pasts, because nothing could land there and live.

The trips use real numbers: planet positions by date, everybody's gravity at once, the fuel in the tanks, and a launch window worked out for each trip. A Moon trip takes 4 days and a Mars trip 300, so time runs fast by itself in the quiet parts and slows down when something happens.

![Landing on Mars](mars.jpg)

| Key | What it does |
| --- | --- |
| F, or , and . | Hurry the quiet parts, or set the speed yourself |
| Y | Take the controls, or give them back to the crew. On the menu page Tab chooses who flies the landing |
| W S, A D, Q E, Shift Ctrl, Z X | Flying by hand: nose, roll, throttle, full power, engines off |
| U | After landing: send out the robots, then drive the rover |
| J | Change between rover and drone. W S A D drives, Shift and Ctrl take the drone up and down |
| 0 to 6 | Film view, third person, down, up, on the ground, rover, drone |

The ground at the landing sites is made up in the style of the real places, not copied from survey maps. Trips have no sound and no damage yet.

![The rover on the Moon](moon.jpg)

From the command line: `salvus --to mars --leg land` starts at the landing. `--leg` takes depart, cruise, arrive, orbit, lower, entry, brake, land, down or past, `--after 20` goes 20 seconds further, and `--eye rover` picks the camera.

## In the cabin

Four people sit on board: commander, pilot, engineer and specialist. They read the gauges out loud, look at whoever is talking, and reach for the control that carries out the decision: the fire bottle, the stage split, the parachutes or the escape handle. What they decide is what the autopilot really does, and every number on the three displays comes from the flight. Alarm lights, g forces, weightlessness and re-entry glow follow the flight too.

![The crew during an emergency](cabin.jpg)

The displays say who is in charge. Today that is always the crew. `--in-charge salvus` shows what it looks like once the AI makes the decisions: the crew keeps its hands off, and Salvus speaks. It is only a preview, since the same autopilot still flies underneath. In code it is `Cabin::inCharge` in `app/cabin.hpp`. The layout follows what NASA and others have published about real capsules, with a design of its own.

### In your seat

Press **K** to sit down. The row at the top of the screen shows the four seats from left to right, as they stand in the cabin: specialist, commander, pilot, engineer. The white one is yours. **Click** another to move there, or press **J** for the seat on your left and **K** for the one on your right. It works while paused too. Leaning in on a display hides the row, the keys still work. Five displays show two pages each, and everything you see can be used with the mouse:

- **Click** a button on a display, one of the page keys under it, or a switch on the console. Switches under a red cover need a second click within five seconds.
- **Drag** to look round, use the **wheel** to zoom, and **right-click** a display or a switch to lean in. Right-click again to lean back.
- Pages: flight, orbit, burn, docking, engines, tanks, thrusters, power, cooling, cabin air, heat shield, parachutes, hull cameras, radio, timeline, checklist and alarms. **Docking** is the view out of the port with distance, speed, how far off the line and how crooked, and the switches for nose cover, lights, ring, hooks and hatch.
- The crew opens the page it needs, flips each switch by hand, and the two grips move with the hands that fly.

The displays only know what the sensors say. Sensors can be wrong, and nothing on board names the cause of a problem. When the crew flies, their hands do the same things on the same switches, and you can watch them or step in. The pages are in `app/cockpit.cpp`, the room in `app/room.cpp`.

### The work on board

On the station flight nobody is just along for the ride. The crew works like this, and so do you when you fly:

- **Timeline.** What is due and by when, what comes later, every go from control and every number that was written down. Touch a line to open its procedure. Fast forward stops when something comes up and again when it is late. Mission control has the same list and asks when you are behind, and without the tests there is no go. The end screen counts what was done on time, late or never.
- **Checklist.** Procedures like in a real flight book: numbered steps with the page to look at, limits, and where each finding leads. It never says which finding is the right one. Read the gauge, judge it against the limit, and touch the line that fits. Switches are thrown on their own page or on the console, and tests are started there too.
- **Writing down.** Routine checks ask for a gauge reading, typed in on the keypad or the keyboard. Control sees the same gauges and says when a number is wrong.
- **Burns.** Ten minutes before a burn control reads up the numbers: start time, metres per second ahead, up and right, how long. Type them in, compare the total, the high point and the low point the computer works out with the ones from control, then LOAD. TURN two and a half minutes before, ENABLE in the last 15 seconds, or nothing happens. STOP ends it. The computer flies exactly what was typed, also when it is wrong. You can fly the burn by hand instead.
- **Leaks.** Hold the detector to five places and compare the loudness. A hiss carries to the places next to it, and a patch in the wrong place takes two and a half minutes and helps nobody.
- **Sensors that differ.** A comparison shows both next to what the computer's model expects. Which one to believe is up to you.

![Burn numbers going in, with the procedure below](burn.jpg)

The procedures are written after public ones for crewed ships, made shorter. They are in `core/src/panel.cpp` (alarms) and `core/src/timeline.cpp` (routine work).

### On the radio

Mission control talks to the crew all the way: it gives the go for each step, reads up the numbers for each burn, checks what was typed in, asks for work that is late, and hears what the crew finds. The crew asks for its next go, and near the station the station answers too. Everybody only knows what the gauges and reports say. In the glowing air of the re-entry there is no signal, and nobody hears anybody for some minutes. The last calls stand on the radio page, and `app/talk.cpp` has the lines.

For recordings: `--camera cockpit --seat 1 --mouse "1:0.5:0.4c,3:0.3:0.6r"` sits in the pilot's seat, moves the mouse and clicks (c) or right-clicks (r) at those times.

## Recording

For a live capture, press H to hide the text and record the screen with OBS or similar.

For a perfectly smooth clip on any machine, let Salvus render every frame to disk, with the matching sound in `sound.wav`, and join them with ffmpeg. The size can be larger than your monitor, so 4K works too:

```
salvus meteor-ascent --from 62 --seconds 7 --size 1920 1080 --fps 60 --record frames
ffmpeg -framerate 60 -i frames/frame_%05d.png -i frames/sound.wav -c:v libx264 -crf 18 -pix_fmt yuv420p -c:a aac -b:a 256k clip.mp4
```

Add any of these to change the look:

| Option | What it does |
| --- | --- |
| `--time sunset` | Light: `morning`, `day`, `sunset` or `twilight` |
| `--camera engines` | One view for the whole clip: `third-person`, `body-down`, `body-up`, `engines`, `staging`, `flap`, `tracking`, `pad`, `cabin` or `cockpit`. Without it a recording uses `auto`, which cuts between shots by itself |
| `--quality ultra` | Sharpest shadows, clouds and edges |
| `--blur 8` | Real motion blur: 8 pictures averaged into every frame |
| `--cinema` | Widescreen bars and no text |

`--press 2:down,3:enter` presses keys at set times, so the menus can be recorded too. `salvus --help` lists the rest.

![The booster explodes](explosion.jpg)

## Sound

Every sound except the voices is made by the program while it runs, from noise and tones.

The crew, mission control and the station speak with computer-generated voices. No person was recorded for this project: the phrases were spoken ahead of time by the open speech model [Supertonic 3](https://huggingface.co/Supertone/supertonic-3), and the program puts them together and adds the radio: clicks, hiss, and the beeps at the start and end of a call from the ground. The model's licence claims no rights in what it says, so clips can be posted, but asks that people are told the voices are machine generated. So when you post a clip with voices, say so in the description. Details are in [app/assets/voices/CREDITS.md](../app/assets/voices/CREDITS.md), and [tools/voices/speak.py](../tools/voices/speak.py) shows how to record new lines.

- Outside, sound takes time to arrive. From the far camera the engines light in silence and the roar rolls in afterwards. Over 3 seconds the wait is shortened.
- Distance and thin air take away loudness and high notes. In space, outside views are silent. Cameras on the hull and in the cabin still hear the engines through the structure.
- An emergency sets off the cabin alarms: two tones in turn for trouble, a slow siren for fire, a harsh klaxon when the air is leaking. Views near the ship pick them up faintly, as over the radio.
- When a flight is lost, the siren at the base starts, and rescue crews with sirens head for whatever came down.

`app/synth.cpp` makes the sounds and `app/soundscape.cpp` decides what can be heard from where.

## Simulation without graphics

`salvus_cli` flies missions with no window, thousands of times faster than real time.

```
salvus_cli --list                 # all missions
salvus_cli rocket salvus --fly 20 # check a design from the rocket builder and fly it 20 times
salvus_cli shield-orbit --log 60  # fly one, print the state every 60 s
salvus_cli station --batch 100        # 100 flights to the station, takes some minutes
salvus_cli station --batch 100 --vary  # the same, with every number nobody knows for sure drawn from its range
salvus_cli random --batch 400     # 400 random disasters and how they ended
salvus_cli meteor-ascent --plan hold --batch 200   # always make the same choice after the strike
```

The same mission and seed always give the same flight. After a hit the crew normally judges from its gauges what to do; `--plan` makes it always `escape`, `hold` (on the way up: until the air is thin, then split; in orbit: work the checklists but always wait for the base), `split` at once (in orbit: come down at once), or `carry-on` as if nothing happened. The viewer takes `--plan` too.

## How it is put together

| Folder | What is in it |
| --- | --- |
| `core/` | Physics, vehicle, damage, missions and the rule-based autopilot. No graphics and no dependencies. |
| `app/` | The 3D viewer: raylib for the window, custom shaders for everything on screen. |
| `tools/` | The command line runner. |
| `tests/` | Unit tests and whole-flight tests. Run with `ctest --test-dir build -C Release`. |

The physics is six degrees of freedom in double precision, stepped 50 times a second with RK4, over a rotating Earth with a bulge at its waist, a layered atmosphere, wind and gusts, and entry heating. The vehicle is a list of modules (tanks, engines, flaps, parachutes and so on), each with its own mass and health. Damage changes the modules, and the flight changes because the forces do. Oxygen and methane sit in separate pressurised tanks, leaks follow the size of the hole, fire takes engines one at a time, stages can run into each other, and the crew's limits are NASA's. `tests/test_physics.cpp` checks these against real flights, and `tests/test_apollo.cpp` flies Apollo 11's first stage to within 1% of NASA's numbers. [How real is it?](physics.md) lists what has a source, what is a guess and what is left out.

The viewer only reads the simulation, so the graphics can be replaced or improved without touching the physics.

### Where the AI will go

`Sim::observe()` returns what the flight deck shows as 192 numbers, and there are two ways to fly: a simple `Command` (this much thrust, point there), or `Controls`, which sets every engine, flap, thruster, pod valve and parachute on its own (24 engines, 4 flaps, 24 thrusters, 5 parachutes). A mixer turns the first into the second and shares the work between the parts that still work. Set `sim.useMixer = false` to drive the parts yourself; `Sim::gauges()` says what each one is really doing. Parts take real time to answer: 2 s to start a main engine, 30 degrees a second for a flap. The built-in autopilot uses only `Command`, plus the switches for the fire bottles, so a trained policy can take its place. Python bindings and training come later.

## Notes

The rocket, base and missions are fictional and not connected to any company or agency. The font is Rajdhani, under the [SIL Open Font License](../app/assets/Rajdhani-OFL.txt).

The planet maps are by [Solar System Scope](https://www.solarsystemscope.com/textures/), under [CC BY 4.0](../app/assets/worlds/CREDITS.md), made smaller.
