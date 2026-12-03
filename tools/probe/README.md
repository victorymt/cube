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

## Why location verification is not optional

Probes in this repo measured the wrong thing repeatedly, and the numbers were
believed. One divided map coordinates by 16 to find the camera's chunk, landed on
face 0 instead of the scene's face 3, reported 3.5 sections per column where the
live counters said 6.8, and the bad figure displaced the counted one for three
rounds of correction.

Nothing in that probe had to say where it thought it was, so nothing could catch
it. Every probe built on `probe_support.h` now states its location and lets the
engine resolve it:

```c
ProbeContext probe;
ProbeOpen(&probe);              /* reads PROBE_SCENE and PROBE_REPORT */
SurfaceCubeChunkKey chunk;
ProbeChunkOf(&probe, &chunk);   /* resolves the scene's `surface address` */
...                            /* sample around `chunk` */
return ProbeClose(&probe);
```

`ProbeOpen` prints the scene's declared address and the run's real player and
camera positions, so a probe never carries a hand-copied camera constant. A probe
that resolves a location some other way passes it through `ProbeRequireChunk`,
which exits non-zero and names both chunks when they disagree.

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
| `list` | list scaffolds |
| `clean` | remove `.probes/bin` |

`.probes/` is ignored by git. A probe worth keeping belongs under
`docs/performance/<record>/`, next to the measurement it supports; the draw probe
from the 2026-11-30 record lives there.

## Test

`make test-probe-tool` checks the driver's four location paths: correct
resolution passes, a wrong derivation is rejected with both chunks named, a
missing scene refuses, and the opt-out runs but marks itself unverified. The guard
is verified by mutation — disabling the mismatch check makes the test fail.

## Limits

The driver checks *where* a probe looks, not *whether its measurement means
anything*. A probe can still be slow, mis-scoped or badly reasoned. `AGENTS.md`
covers the rest: counters beat probes, three runs with their spread, and check the
render environment before trusting a frame number.
