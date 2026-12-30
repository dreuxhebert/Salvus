# How real is it?

The aim is that at most a few percent of this is made up. This page says what comes from a source, what is a guess, and what is missing on purpose.

## Checked against real flights

`tests/test_apollo.cpp` flies the first stage of Apollo 11 through the gravity, air, drag and engine model of this simulation, with the real weights and fuel flow. One number is tuned, the lean at the start.

| | NASA, 16 July 1969 | Here | Off by |
| --- | --- | --- | --- |
| Speed when the centre engine stops (135 s) | 1,979 m/s | 1,992 m/s | 0.6 % |
| Height then | 44.0 km | 44.1 km | 0.1 % |
| Speed when the others stop (162 s) | 2,764 m/s | 2,769 m/s | 0.2 % |
| Height then | 66.1 km | 66.1 km | 0.1 % |
| Hardest push on the crew | 3.94 g | 3.91 g | 0.9 % |
| Highest air pressure, standard air | 35.2 kPa | 32.8 kPa | 7 % |
| Highest air pressure, summer air near the tropics | 35.2 kPa | 35.4 kPa | 0.5 % |

Sources: Saturn V Flight Evaluation Report AS-506; NASA SP-4029; summer air from ITU-R P.835.

`tests/test_physics.cpp`, `tests/test_controls.cpp` and `tests/test_nature.cpp` do the same in smaller pieces: Falcon 9, Space Shuttle, Crew Dragon and Challenger numbers, NASA's limits for people, how fast the bulge turns the space station's orbit.

## What the flight goes through

| What | Where it comes from |
| --- | --- |
| Gravity with the planet's bulge | WGS 84, J2. The station falls round the planet like the ship |
| Air | US Standard Atmosphere 1976, a little thicker or thinner each day |
| Wind | Trade wind, jet and stratosphere of a launch base near the equator, gusts, and a forecast that is close but not right. The pilot only knows the forecast. Above 30 mph at the tower nobody launches |
| Drag of the falling hull | Round cylinder: 0.7 below the speed of sound, 1.2 above |
| Where the ship thinks it is | 7 to 20 m and a few cm/s off in orbit. In the glowing gas of re-entry there are no satellites and no radio: a few hundred metres off by the end, then the signal is back |
| Docking sensors | 1 cm and a tenth of a degree close in, worse far out |
| Warmth | About 1.5 t of oxygen and methane boil off in a day |
| Floating fuel | Thrusters push it to the bottom of the tanks for about 20 s before a main engine lights in orbit |
| Sloshing fuel | NASA SP-106: the first wave as a weight on a spring, in each tank |
| Bending rocket | One spring for the whole stack. A sudden gust loads it up to twice as hard as a slow one |
| Breathing | NASA: 0.84 kg oxygen in, 1.04 kg carbon dioxide out, per person and day. The filter needs power |
| No air | FAA AC 61-107B: about 10 s until nobody can move a hand, dead after about 90 s |
| Parachutes | Main ones at 1,800 m, like Crew Dragon |
| Docking | An hour and a half from the first touch to an open hatch, most of it the leak check |
| Debris | Sizes as they are up there: half as wide is eight times as common. Whether a grain gets through follows NASA's formulas for single walls and for walls with a thin shield in front. The bare steel ship stops about 2 mm, the shielded capsule about 5 mm |

## What is a guess

Everything nobody can look up is in one table, `core/src/guesses.cpp`, with the value used and the range the true one probably lies in: how a spray of debris spreads, how long a fire takes, how strong the whole rocket is, how much a new design gains in weight. `salvus_cli station --batch 100 --vary` draws a new set for every flight. An AI has to be trained that way, or it learns our guesses by heart.

Two more things are choices, not physics. A hit that matters happens on every flight; really it is about one in many thousand (`Scenario::hitChance`). And the capsule is hit in about a third of flights, far more often than its size and shield would give.

## The rocket itself

`core/src/design.cpp` is the data sheet. Weights, strengths and heat limits are typed in there, not worked out from a material yet. Each is a `Figure` with a mark that says so. The rocket builder will calculate them from real materials and set the mark; the simulation does not have to change for that.

## Left out, and why

| What | Why |
| --- | --- |
| The Moon's and the Sun's pull, sunlight pushing | Move a ship by some metres in a day. Navigation takes it out |
| A station that moves when bumped | 120 t at 10 cm/s against 420 t is 2 cm/s, and it corrects that itself. Its weight does count in the bump |
| Bending that fools the steering sensors | Real computers filter it out, and there is no flight data for a made-up rocket |
| Engines that get weaker with use | There is only a small chance that one does not start. Two or three starts a flight are far below what engines are tested for |
| The shape of the planet | Gravity has the bulge, the ground is a ball. The base is near the equator, where the difference is a few metres |
| Air over other places | One kind of weather, that of the base. Emergency landings elsewhere get it too |
| Ice, lightning, rain | Nobody launches in them |
| Radiation upsetting computers | Rare in a day at this height |
| Fuel moving while the ship falls belly first | The landing fuel sits in small tanks of its own |
