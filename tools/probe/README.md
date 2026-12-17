# Probe driver

Throwaway C probes that link the game's real objects, for questions the DSL does
not answer: how long a function takes, what a loop actually iterates, whether a
derived value matches the engine's.

```sh
sh tools/probe/probe.sh new myprobe          # scaffold .probes/myprobe.c
sh tools/probe/probe.sh run myprobe \
    --scene docs/performance/homeworld-draw-2026-11-30/seam.dsl \
    --run-dir .review/gpu-seam-1             # build, then run
```

`make` must have run first, because a probe links `build/normal/modules/*.a`. The
driver reads the real compiler and linker flags from `build/normal/.build-config`
rather than restating them, so a hand-written `cc` line cannot drift from the
project's.

## Offline Homeworld terrain preview

After a normal build, Python 3 and the built-in `@terrain` probe can compare
seeds without opening a game window. The default run places the same cut
through the karst site for the default world and seed 1234.

```sh
make modules
python3 tools/probe/terrain_preview.py
python3 tools/probe/terrain_preview.py --index 1 --seed 1234 --out build/other-karst
python3 tools/probe/terrain_preview.py --scene docs/visual/homeworld-edges.dsl \
    --index 1 --step 1 --radius 32 --seed 0 --seed 1234 --local-scale --out build/edge
python3 tests/test_terrain_preview.py
```

Open `build/terrain-preview/terrain.svg` or use `--out` to choose another
directory. The image is self-contained. The adjacent `terrain.csv` preserves
each resolved face, U and V even across a cube seam. The probe verifies the
centre column against the scene for every seed. The scene supplies **only the
address**. A custom scene uses its last address unless a zero-based `--index`
is supplied. The two addresses in `tools/probe/karst.dsl` are a probe fixture.
The preview always uses varied Homeworld terrain, without saves, edits,
decorations or weather. Repeat `--seed` for up to six distinct seeds. Zero
selects the engine default. `--radius` counts samples on each side of centre,
and `--step` specifies the spacing in face cells. A wide stride can miss a
narrow passage. Every sampled column still uses full resolution.

- Elevation and section scales are shared across seeds. Use `--local-scale` to
  give each seed its own elevation ranges if one seed is a deep sea and another
  is a mountain. `grade` is the largest
  absolute rise divided by chord distance to a cardinal grid neighbour using
  engine positions at radial zero. The separate `slope` column is the drainage
  model's slope. Both are ratios. The colour scale saturates at 100% grade.
- The third map prioritizes large galleries and islands over surface ice,
  surface water and dry channels. `Both` means a gallery beneath an island.
  The `layers` field records `C:low:waterEnd:high` for cavities and
  `R:low:low:high` for detached rock. All ranges are half-open.
- The dashed line selects `dv=0`. Hover over a section column for its address.
  The probe scans every radial metre down to at least 128 m below the lowest
  sampled ground and 64 m below the deepest large gallery, within world bounds.
  The `section` field stores `start:kind` runs separated by `|` and a final
  exclusive end. `A`, `R`, `W`, `I` and `L` represent air, solid, water, ice and
  lava. This cut also records fine caves absent from the large-gallery map.

## Landscape survey grids

`python3 tools/survey/survey.py scan --help` describes the multi-seed survey.
The survey calls the same `@terrain` probe once per grid. For a small standalone
example with a single address and seed, run these commands from the project root
after `make modules`.

```sh
mkdir -p build/survey-grid
printf 'surface address 0 43601 24157 0 0 0\n' > build/survey-grid/anchor.dsl
sh tools/probe/probe.sh build @terrain
PROBE_BODY_ID=0 TERRAIN_GRID=build/survey-grid/terrain.csv \
    sh tools/probe/probe.sh run @terrain --reuse --scene build/survey-grid/anchor.dsl \
    -- --survey-fine 3 8 1234
python3 tests/test_survey_sample.py
```

The arguments after `--survey-fine` are radius, spacing in face cells and one
unsigned 32-bit seed. Zero selects the default seed. A radius of 1 to 96 and
spacing of 1 to 65535 are allowed up to a half-face extent in either direction.
`--survey-coarse` omits the radial section. Each remaining sample still uses
`TerrainCubeSampleColumn` at full resolution. A sparse grid can miss small
features, and ranking needs a finer grid before visual review.

Both survey formats append `x,y,z,sea_level,water_level` to the preview CSV.
The first three are the engine's `SurfaceCellCenter` coordinates at radial
index zero and preserve the local chord distances between samples. Surface
water has a `water_level` only where `surface_water` is 1. Use `ocean_depth`
and `sea_level` for submerged ocean floor. `du,dv` give the offsets on the
sampling grid. Use each row's resolved `face,u,v` to revisit the sample,
especially across a cube edge. The location proof checks the actual centre
column against the DSL and records the seed and generator versions.

## Why location verification is not optional

Probes in this repo measured the wrong thing repeatedly, and the numbers were
believed. One divided map coordinates by 16 to find the camera's chunk and reported
3.5 sections per column where the live counters said 6.8; the bad figure displaced
the counted one for three rounds of correction. Another read the scene's address in
the wrong shape and sampled a different cube face.

Nothing in those probes had to say where they thought they were, so nothing could
catch it. Every probe built on `probe_support.h` now states its location and lets
the engine resolve it:

```c
ProbeContext probe;
ProbeOpen(&probe);              /* reads PROBE_SCENE and PROBE_REPORT */
SurfaceCubeChunkKey chunk;
ProbeChunkOf(&probe, &chunk);   /* resolves the scene's `surface address` */
...                            /* sample around `chunk` */
return ProbeClose(&probe);
```

The address is not parsed here at all: each scene line goes to
`DebugControlParseText`, the same parser the game uses, which works without a game
because `DebugControlInit` only assigns fields. The first version of this driver
decoded `surface address` itself, guessed the field order, and resolved the seam
scene to another cube face — so the driver now has no way to be wrong about a syntax
it does not read. `test-dsl-authority` fails if any command literal appears in a
`scanf` format outside `src/core/debug_control.c`.

The syntax reads oddly enough to be worth stating anyway: `surface address FACE U V
ALTITUDE YAW PITCH` — six fields, no body id, and the fifth is blocks above the
sampled terrain, not an absolute radial.

Before a line reaches the parser it is prepared the way the documented statement
syntax allows: surrounding whitespace is not significant and a trailing semicolon is
optional on every statement, so an indented address inside a `repeat` block reads the
same as a bare one.

Whitespace means what the interpreter means by it, which is `isspace` — a hand-listed
subset of space, tab and newlines made `...;\f` keep its semicolon and fail to parse.
Recognising that a line means to be an address is likewise matched to the parser's
format string: case-insensitive, any amount of whitespace between the two words, and a
word boundary after. That precision is load-bearing rather than pedantic, because the
two mistakes point opposite ways — too strict and a malformed last address is skipped,
silently falling back to an earlier one; too loose and ordinary lines get refused.

Two kinds of line are refused rather than guessed at. A line that names the command
but does not parse is a broken scene — the engine fails the run on it — so skipping it
would let a malformed last address fall back to an earlier one and report a location
the run never reached. A line using `${...}` is expanded by the interpreter before
parsing, and a probe has no variables to expand it with, so it says so instead of
blaming the parser.

`ProbeOpen` also prints the run's real player and camera positions, so a probe never
carries a hand-copied camera constant. A probe that resolves a location some other
way passes it through `ProbeRequireChunk`, which exits non-zero and names both chunks
when they disagree, and `ProbeClose` rejects a probe that took a scene but never
resolved it.

A scene is a program and may set the camera more than once
(`tests/scenes/cube_tree_generation.dsl` sets it three times). The engine ends at
the last address, so that is the default; `PROBE_ADDRESS_INDEX=n` selects another,
and the chosen index is always printed with the total count.

Two values cannot be resolved in a probe process, and both are reported rather than
guessed silently:

| Variable | Why it is needed |
|---|---|
| `PROBE_BODY_ID` | A probe has no world, so `WorldCurrentSurfaceId()` reads the zeroed default. That is body 0, which is Homeworld and wrong for a planet scene. |
| `PROBE_ADDRESS_INDEX` | Which of the scene's addresses to study; defaults to the last. |

The altitude is parsed and printed but not applied to a radial, because the engine
takes the radial as `floor(sampled elevation + altitude)` and that needs the live
world's terrain. It does not affect the chunk: `SurfaceCubeChunkAt` maps a cell to
its chunk from face, u and v alone.

Addresses the engine would reject are rejected here too: u/v outside the face,
non-finite altitude/yaw/pitch, `|pitch|` beyond pi/2, and an altitude too large to
become an int radial. A scene with more than 16 addresses is refused rather than
truncated.

Running without `--scene` is an error, not a warning. A probe that genuinely
studies no location — a pure-function microbenchmark, say — sets
`PROBE_ALLOW_UNVERIFIED=1`, and the output is marked `UNVERIFIED` so it cannot be
mistaken for a verified measurement.

## Commands

| Command | Effect |
|---|---|
| `new <name>` | write `.probes/<name>.c` from the scaffold |
| `build <name>` | compile to `.probes/bin/<name>` |
| `run <name> --scene <f> [--run-dir <d>] [-- args]` | build, then run |
| `run <name> --reuse --scene <f> [-- args]` | run a probe built at the start of a batch, rejecting newer source, support header, build config or module archives |
| `list` | list scaffolds |
| `clean` | remove `.probes/bin` |

`.probes/` is ignored by git. A probe worth keeping belongs under
`docs/performance/<record>/`, next to the measurement it supports; the draw probe
from the 2026-11-30 record lives there.

## Test

`make test-probe-tool` covers the whole surface: correct resolution (asserting the
chunk's face, not just u and v, because a wrong face is the bug that got through
once), a wrong derivation rejected with both chunks named, a scene that is never
resolved rejected at close, a missing scene refused, the opt-out marked unverified,
the last-address rule and its override, both variables' parse failures, and every
address shape the engine rejects.

Each rejection asserts the *reason*, not merely a non-zero exit: an exit code alone
would also be produced by a parser that failed to read the scene at all, so it would
pass with the guard removed. For the same reason the out-of-range index cases name
the index message rather than any failure.

Every guard is mutation-checked: neutralising the chunk comparison, removing the
close check, taking the first address instead of the last, swapping the face/u/v
fields back, narrowing the finiteness check to one field, dropping the altitude
range check, or removing the negative-index check each turn the test red.

## Limits

The driver checks *where* a probe looks, not *whether its measurement means
anything*. A probe can still be slow, mis-scoped or badly reasoned. `AGENTS.md`
covers the rest: counters beat probes, three runs with their spread, and check the
render environment before trusting a frame number.
