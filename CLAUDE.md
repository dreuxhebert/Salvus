# Salvus

A 3D rocket simulator in C++20. The end goal is an AI, trained in the simulation, that gets the crew home after damage.
Overview: `README.md`. How the code is laid out: `docs/manual.md`, "How it is put together". Roadmap: "What's next" in
`README.md`, and the numbered list in `docs/free-design.md` for the rocket builder.

## Build and test

Simulation only, no graphics. Use this for work in `core/`, `tools/` and most tests:

    cmake -S . -B build-core -DSALVUS_BUILD_APP=OFF && cmake --build build-core --config Release --parallel

Quick check while working, about 45 s. Leaves out the slow whole-flight tests:

    build-core/bin/salvus_tests -m -sfe='*test_core.cpp,*test_player.cpp,*test_station.cpp,*test_strike.cpp,*test_mission.cpp,*test_talk.cpp'

One file or one test: `-sf='*test_rocket.cpp'` or `-tc='builder*'`.

All simulation tests, once before a pull request, about 3 min on 4 cores (`ctest` runs the same ones in about 6):

    ls tests | xargs -P 4 -I{} build-core/bin/salvus_tests -m -sf='*{}'

For changes in `app/`, build everything into `build` (see "Build it yourself" in `README.md`), run
`build/bin/salvus_cockpit_tests`, and record a frame to look at. `.github/workflows/build.yml` has working `--record` lines.

## Rules

- `core/` uses only the standard library. Graphics stay in `app/`, which reads the simulation and never changes its physics.
- The same mission and seed must always give the same flight. No clocks and no unseeded randomness in `core/`.
- The crew and the future AI only see gauges, through `Sim::observe()`. Never let them see what really broke.
- Every physical number has a source or is called a guess. Guesses about the flight go in `core/src/guesses.cpp` with a range;
  the builder's are listed in `docs/physics.md`.
- Old rocket files and ready-made designs keep giving the same numbers, unless the spec says otherwise.
- Never loosen a test's tolerance or delete a test to make it pass. Say that it fails, and why.
- New `.cpp` files must be added to `CMakeLists.txt` by hand.
- When behaviour changes, update `docs/manual.md` or `docs/physics.md` in the same pull request.
- Never push to `main` or merge. Every push to `main` that passes its tests is published as a public download.

## New features

1. Copy `docs/specs/TEMPLATE.md` to `docs/specs/<feature>.md`. Interview the user until no question is open. Write no code yet.
2. Build it in a fresh session, on its own branch, from that spec. If the spec turns out wrong, stop and ask.
3. Run the tests. Then save the change with `git add -N . && mkdir -p build-core && git diff origin/main > build-core/review.diff`
   and have the `spec-reviewer` agent check that file against the spec. Fix what it finds.
4. Open a pull request with the spec linked and the proof that it works. The user merges.

Small fixes need no spec.
