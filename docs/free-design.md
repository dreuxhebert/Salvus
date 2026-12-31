# Building any rocket: the plan

Goal: starting from nothing, designing a rocket here is as hard as in real life, minus welding and buying parts.
Nothing says "good match". You choose, and physics answers. Guided mode, the ready-made rockets, the real pieces and
every old design file keep working. The design stays one readable JSON file, and `salvus_cli rocket` judges it without
graphics, so an AI can try hundreds of thousands.

## Why a new format

`salvus-rocket/1` is one list of parts from the nose down. Every part is round, sits on the axis and is as wide at the
top as at the bottom. Weight, climb, wall loads, test flight and drawing all assume that.

## `salvus-rocket/2`

A file without the new keys means exactly what it meant before. `write()` says `/1` as long as none of them is used.

**1. Branches: anything anywhere.** The main stack stays `parts`. Next to it:

    "branches": [{
      "id": "b1", "name": "Side booster",
      "on": "p8",              part it is fixed to, in the main stack or in another branch
      "at": 0.1,               where on that part, 0 lower end, 1 upper end: the lower end of the branch sits there
      "angles": [0, 180],      one copy at each angle in degrees, any angles
      "gap": 0.3,              m between the two hulls
      "lean": 0, "roll": 0,    degrees outward, and around its own axis
      "join": {"mat": "7075", "area": 40, "n": 2},   struts: metal, cm2 each, how many at each end
      "drop": {"when": "empty", "t": 0, "push": 15}, never, empty, or time (s); how hard it is pushed away
      "feed": false,           its tanks also feed the engines of what it hangs on
      "parts": [ ...the same parts as in the main stack, from the nose down... ]
    }]

A branch can be a whole rocket, one tank, one engine or one thruster. Uneven angles are allowed: the balance point then
leaves the axis, and the engines must lean to hold it or the rocket tips over.

**2. Shapes.** `"shape": [[0, 1], [0.4, 1], [1, 0.4]]` on any part, with `"curve": "smooth"` or `"straight"`: height (0 lower
end, 1 upper end) and radius as a share of half the width `d`, so pulling `L` or `d` stretches the drawing. Volume, wall
area, drag and stress come from the drawn line.

**3. Engines from inside.** `"custom"` grows: chamber length and contraction, cooling channels (count, width, depth,
wall, metal), pumps (speed, pressure), cycle (pressure-fed, gas generator, staged, expander), nozzle length and share of
the bell that is cooled. Worked out: wall temperature, pressure drops, pump power against turbine power, weight from
the metal. What can go wrong: wall melts, coolant boils, pumps suck gas, turbine too weak, flow tears off the bell.

**4. Insides, after the first playable piece.** `"inside": [{"kind": "battery", "at": [x, y, z], ...}]` on any part:
batteries, computers, valves, pipes, backups. Each has a weight, a place, a job and links to what it serves.

## Order, core before screens

- [x] 1. Branches: data, read, write, limits, weights, balance point
- [x] 2. Climb with branches: thrust, burning side by side, dropping, feed, drag
      Still simple: only a branch's lowest stage burns; an engine without tanks drinks from the holding stage; that
      stage needs an engine of its own; two side tanks cannot share one mixture; a leaning engine only loses push.
- [x] 3a. Off-axis balance against the steering (`Report::tip`), strut stress (`Hung::strut`)
      Rules of ours: struts slant 45 degrees, feet weigh as much as the struts, both ends share the push evenly. Struts
      that buckle and drag on one side only are left out.
- [x] 3b. Loads on the walls of the branches themselves; `lightest()` sizes them too. Wind bending on them is rough.
- [x] 3c. Wind on the side parts goes through both rings of struts into the hull, in the calculation and in flight
- [ ] 3d. The dent a strut makes in the hull
- [x] 4. Shapes (`Part::shape`, `sideOf()`): volume, wall, ends, crumpling at the narrowest place, extra drag of blunt noses and steps
      Simple: pressure stress uses the widest place, drag is Newton's rule times a guess, side wind sees only both ends. The
      usual tapering bays are still checked at their wide end only, or old designs would change (the bay of the ready-made
      Salvus would drop from 1.09 to 0.91 of the safety rule); to be decided.
- [x] 5. Engine from inside: `lookInside()` in core/src/engine_inside.cpp, `"custom": {..., "inside": {...}}` in the file
      Against the Shuttle's engine at 109 %: heat at the throat 164 MW/m2 (published 160), wall 1027 K (850 to 1030),
      lost in the channels 108 bar (66 to 88, so ours is too high), 445 s (452), 2323 kN (2279), 3.3 t (3.2).
      Two guesses (extra gas heat, stirring at the bend) were set with this engine, so it is no fair test.
      RL10A-3-3A, not used for tuning: heat 9.9 MW (8.4), lost 19 bar (17), hottest metal 1023 K (1042 at start). Its tube depth is
      our guess. F-1: the soot layer was set with its 16 MW/m2, then push and fuel use are within 2 %; its weight comes out
      6.7 t (8.4). The real tubes were pressed into shape and nobody publishes that shape, so the depth is a guess, and
      ours still warns that kerosene bakes onto the tubes.
      Found on the way: the old short formula gives the "simple" cycle 4 % MORE from its fuel than the full one, which is
      the wrong way round. Left alone so that old designs keep their numbers; to be decided.
- [x] 6. Test flight: branches push, feed, drop, tear off and break. After the main stack, `TestFlight::rocket().parts` holds every
      copy of a branch as its own run of parts (`Piece::sides` says where each hangs).
      Left out: a dropped booster never hits the rocket, sideways strut loads, thrusters on branches.
- [x] 7. CLI (`salvus_cli rockets`, one design on each line): every result as JSON, a batch mode for many designs in one run
- [x] 8. Hall: draw, place, turn, drag branches; pull shapes by hand; engine screen (`app/beside.cpp`). Not in yet: the shelf's cards for parts of a branch, picking up a main part and dropping it beside the rocket
- [x] 9. Ready-made rocket with side boosters (`heavy`, Delta IV Heavy)
- [ ] 10. **Next.** Insides

Rules: only what cannot exist is refused, everything else flies and shows what happens. Every number has a source or is
called a guess. Old designs must give the same numbers as before (a test compares them).
