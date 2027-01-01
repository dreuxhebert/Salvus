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

## The booster that comes home

What the AI trains on (`core/src/landing.cpp`). It is the booster of every launch with the gear to land, in the same wind, air, sloshing fuel and varied guesses as the station flight.

| What | Where it comes from |
| --- | --- |
| Weight | The same 35.6 t as at launch. That is already 10 t above Falcon 9's 25.6 t, which carries its legs and fins |
| Engines | The same nine, 40 to 100 % power. Nearly empty, one engine at 40 % still pushes 1.2 times the weight, so it cannot hover, like Falcon 9 |
| Two more starts for each engine | A choice. Real engines carry igniter fluid for a few starts, and Falcon 9 only for three of its nine |
| Four fins at the top, 9 m² each | Sized here so that it does not swap ends with the fixed fins at the bottom. New Glenn has both kinds too |
| Cold gas thrusters | 1,500 N each, 70 s: a guess. They matter only above the air |
| Where it starts | 58 to 70 km up at 850 to 1,200 m/s downwards. A choice, made to look like a Falcon 9 that flew back to its launch site |
| Air pressure from below | Over 90 kPa (70 to 120) starts to tear at the engines. A guess, in the table. It is why the booster has to brake before the thick air |
| Damage | How often each fault happens is a choice, made to learn from, not a real failure rate |

Engine faults are found out the way a real controller does: when a running engine quits, or when one does not answer a start. A stuck engine bell or fin is found when it does not go where it is told.

## The rocket itself

`core/src/design.cpp` is the data sheet. Weights, strengths and heat limits are typed in there, not worked out from a material yet. Each is a `Figure` with a mark that says so. The missions with a crew still fly this one rocket. The builder below works its numbers out.

## The rocket builder

`core/src/rocket_parts.cpp` holds the materials and engines, `rocket_build.cpp` works out weights, loads and strengths, and `testflight.cpp` flies the result. It needs no window and takes about 2 ms for a design and 40 ms for a flight.

**Walls.** Every wall is checked in every moment of the climb against tearing and crumpling: weight above it times acceleration, pressure inside, and the bending from a storm of 75 m/s at 11 to 14 km, which is a rare bad day over Florida (NASA, 95 of 100 days in February and March are calmer). Ribbed walls follow NASA CR-124075. Strengths are measured values, cut down to what is guaranteed for the metal, and lower along welds. Welds: 2219-T87 from [Springer s11665-014-1013-9](https://link.springer.com/article/10.1007/s11665-014-1013-9), 2195 from NASA 20020015869. Hard 301 steel: ASTM STP46981S. Carbon fibre: NCAMP CAM-RP-2009-015, with a hole in it.

**Weights.** A wall weighs more than its thickness says: weld edges, joints and rounding add 24 % (NTRS 20100026010 and 20130002605, from the Shuttle tank). Tank ends, shared ends and skirts are worked out one by one. Pressure that keeps a thin tank stiff follows NASA SP-8007. Pipes, valves, electronics and steering start from the Centaur D-1T, the one stage whose weights are published item by item (NTRS 19740023233), and are carried to big rockets by the first stage of the Saturn V. Cables follow the University of Maryland's course on launch vehicle design. One number is fitted: how pipes and valves grow with the flow, to the power 0.74.

`salvus_cli weights` builds 16 real stages with their real sizes, fuel, metals and engines, lets the builder choose the walls, and compares. Add `--parts` to see every piece.

| Empty weight | Builder | Real | Off by |
| --- | --- | --- | --- |
| *Never used for the formulas* | | | |
| Delta IV upper stage, 5 m | 3.5 t | 3.5 t | +1 % |
| H-IIA second stage | 2.9 t | 3.0 t | -2 % |
| Soyuz third stage | 2.2 t | 2.4 t (sources: 2.4 to 2.7) | -7 % |
| Saturn I second stage | 5.6 t | 5.2 t | +8 % |
| Zenit second stage | 6.4 t | 8.6 t (8.3 to 8.9) | -26 % |
| *Looked at while working on them* | | | |
| Saturn V, first stage | 136.7 t | 136.1 t | +0.4 % |
| Saturn V, second stage | 43.3 t | 40.0 t | +8 % |
| Saturn V, third stage | 10.7 t | 11.4 t | -6 % |
| Zenit first stage | 28.5 t | 27.6 t (27.6 to 29) | +4 % |
| Delta IV upper stage, 4 m | 2.6 t | 2.9 t | -8 % |
| Angara 1.2 first stage | 8.5 t | 9.8 t (9.7 to 10) | -13 % |
| Centaur D-1T | 2.1 t | 1.8 t | +15 % |
| Centaur of the Atlas V | 2.2 t | 1.9 t (1.9 to 2.3) | +16 % |
| Atlas V first stage | 17.2 t | 20.7 t (20.7 to 21.2) | -17 % |
| Delta IV first stage | 22.0 t | 26.8 t (26.4 to 26.8) | -18 % |
| Antares 230 first stage | 15.8 t | 20.6 t | -23 % |

The five stages at the top are the fair test. They are off by 9 % on average, where the formulas before this were off by about 25 %. The biggest gain is in upper stages, which mostly came out 20 to 40 % too heavy, and in steel balloon tanks, which were two and a half times too heavy: their wall now comes out at 0.3 to 0.4 mm, and the real one is 0.36.

What is not solved: the first stages of Atlas V, Delta IV, Antares and Angara are still 13 to 23 % too light. That is a little worse than before (7 to 20 %), and so is the second stage of the Zenit (it was 10 %): the old rules made engine parts too heavy, which happened to hide what is missing. The walls are not the reason. Sizing them for a much heavier load on top changes the stage by less than 2 %. The missing tonnes are in things nobody publishes: brackets, fittings, plumbing, and perhaps leftover fuel and gas, because it is not said whether "empty" includes them. Different sources for one stage also disagree by up to 15 %. So for a rocket of your own, take the empty weight as good to about 10 %, and up to 25 % on a bad day, not 1 to 3 %.

### Pieces of real rockets

`salvus_cli parts` lists 24 pieces of real rockets that you can build with: whole stages, nose covers, an interstage and an instrument ring. They weigh what was published, each with its source, so they do not have the error described above. Four ready-made rockets use them: Saturn V, Atlas V, Delta IV and Zenit.

- Only the total is published. How it is spread over the tanks and engines, and the walls themselves, are still our estimate. So is how much load a piece can take.
- A piece counts as real while all its parts are there, in order and unchanged. The name, the cargo and how full a tank is may differ. Change anything else and the whole piece goes back to our estimate, and says so. Undo the change and it is real again.
- "Published" is not the same as exact. Sources differ, and where we know of others the range is shown. The fuel, gas or fittings each source counts as "empty" is mostly not said.
- The rest of a rocket is an estimate as before: the spacecraft on the Saturn V, the nose of the Delta IV and the Zenit, and the Zenit's interstage. Computers in a real nose or interstage come on top.
- The Zenit's walls are sized for 13 t of cargo. Real rockets like the Atlas V do not fly in every wind, so its plan allows for only 25 m/s, and with the usual 75 m/s the builder says that the Centaur and the oxygen tank of the first stage would crumple.

Assumed, because no source was found: tank pressures of the Delta, Antares, Angara, Zenit, Soyuz and H-IIA (2.5 bar for hydrogen, 3 for the rest), the metal of the Soyuz, Antares and Angara tanks (AMg6), and a leftover side wind of 25 m/s for Atlas and Centaur, which steer by the winds of the day.

**Engines.** Real ones have their published numbers. An engine you design is worked out from the nozzle equations; the weight of such an engine can be off by half.

**The flight.** Six directions, 50 steps a second, wind with gusts, engines that swing, stages that drop, skin that heats up. The Saturn V built here meets its hardest air push of 33.3 kPa at 85 s; the real one had 35.2 at 83.

**Engines that do not fit** under the hull hang in a balanced ring outside it. The air then meets the area of their nozzles too, and each gets two brackets that weigh as much as the normal engine frame would for its push. That weight is our guess.

**Flights that go nowhere** end with their reason: no engines, nothing to burn, the wrong fuel, too heavy to lift off, or engines that burn into the part below them.

**Guesses in the builder:** brackets for engines outside, brackets and small tanks of the thrusters, how a metal softens as it gets hot, the push of space thrusters at sea level (half), how an engine loses with a wrong mixture, rings against sloshing, a base heat shield of 10 kg/m², and what joints and holders add to a long pipe (as much as the pipe). Where no strength at low temperature could be found, the warm value is used, which is the careful side.

**Not in it:** boosters at the side, stages that land, sloshing, the rocket shaking along its length, metal fatigue, and nose covers that drop off on the way.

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
