# Debug DSL

The debug DSL drives Voxelcraft through a script file or standard input.
Use a Wayland session for visual checks. Use `--debug-simulate` to check
movement, collisions and world loading without a display.

## Prerequisites

### Running the simulation without a window

`--debug-simulate` runs the game loop with a fixed 1/60 second interval
and no display, audio, GPU context or frame limiter. Terrain generation,
collision, flight, ecology and scripted input still run. For a short movement
check or a resident simulation session, run either command from the repository
root after building the game.

```sh
build/normal/voxelcraft --debug-simulate --debug-script tests/scenes/player_strafe_direction.dsl
build/normal/voxelcraft --debug-simulate --debug-stdin --debug-on-demand
```

Supply the flag once with `--debug-script`, `--debug-stdin` or both. It
accepts `--chunk-workers`, `--debug-trace` and `--debug-trace-frames`.
`--debug-visible`, `--debug-hidden`, `--debug-resolution`, `--plugin-dir`,
`--perf`, `--perf-baseline` and `--perf-report` conflict with this mode and
exit with code 2. Keep graphical sessions for visual acceptance and use
fresh processes for performance comparisons.

The `DEBUG_CONTROL ready` line ends with `simulate=1` in this mode.
Use `debug.simulate` in a script to identify the active mode. `status` reports
`simulate=1`, the player and flight state, local terrain availability,
`debug_frame`, `simulation_tick`, `paused` and worker counts. It omits
framebuffer, window and mesh details. The game accepts `input`, `ship input`,
`ui key`, world-space `mouse left` and `mouse right`, `view distance` and
HUD settings. It ignores physical devices. `input manual` reports
`physical_input_unavailable`.

Commands that need the renderer or a screen layout report `code=callback`
with `renderer_unavailable`. This includes `screenshot`, `photo`, `render`,
`water debug`, `stream profile`, `stream audit`, `cga visible`, `map`,
`ui click`, `ui wheel`, inventory UI actions, ship exhaust and dust effects,
and the evolution atlas and previews. The same check applies to reads of
`render.*`, `ui.*`, `perf.*`, `world.map_*`, photo tuning, visual LOD and
mesh upload readiness. A `wait until` on those fields fails immediately.
Use `stream.surface_ready`, `stream.cube.local_terrain_ready` and
`camera.inside_solid` for physical checks. `stream wait` reports
`scope=terrain` in this mode.

Run `bash tests/test_debug_simulate.sh build/normal/voxelcraft` to check
these contracts with `DISPLAY` and `WAYLAND_DISPLAY` unset.

### Window and input isolation

By default, `--debug-script`, `--debug-stdin` and `--perf` select a hidden, silent window
before raylib initializes. Either performance path option also selects the
performance route. `--debug-hidden` explicitly selects this mode. Use
`--debug-visible` to watch a script or interact with the game. Repeated or
conflicting mode flags exit with code 2. Launching the game normally or with
only a resolution or trace option keeps its visible window and audio.

Hidden sessions use the regular OpenGL renderer with MSAA. On Wayland the
bundled GLFW creates an EGL context without a desktop shell role and skips
buffer presentation. `render.vsync` still reports the requested hint. DSL
frames keep their 60 Hz schedule until a profile removes the cap. A hidden
session never opens the audio device, captures or warps the desktop pointer,
or retries window creation visibly. `input manual` cannot reveal a hidden
window. The `GAME_WINDOW` log line records the backend, framebuffer size and
OpenGL renderer. A graphical session is still required.

`make test-debug-graphics-e2e` also runs `tests/test_hidden_window_e2e.py`.
It checks native Wayland requests from startup through shutdown, verifies a
nonblank PNG, runs the GPU timer route and tests EOF, failure and timeout
cleanup. `E2E_KEEP_ARTIFACTS=1` retains the temporary protocol logs.
`run-scene.sh` records the requested `window_mode` in `manifest.txt`.
Use `--interactive` for visible playback without an appended exit.

### CGA structure previews

From the repository root, build with `make`, then open one of these scenes:

```sh
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_house.dsl
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_mineshaft.dsl
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_dungeon.dsl
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_desert_temple.dsl
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_classical_complex.dsl
build/normal/voxelcraft --debug-visible --debug-resolution 1280x720 --debug-script tests/scenes/cga_classical_complex_review.dsl
```

These scenes use the default new-world seed `1448040515`, select varied terrain,
wait for streaming, restore the camera after the wait (gravity can move it),
and capture screenshots. The single-view scenes capture one frame; the review
scene captures four views. They finish with `input manual`, leaving the window
open for exploration; press F to toggle floating mode. Screenshots and reports
are written under `screenshots/` in the working directory.

| Scene | View |
| --- | --- |
| `cga_house` | House front, two windows and doorway near (-1280, 95, -2048) |
| `cga_mineshaft` | Timber supports in an underwater ravine near (-2048, 11, -2048) |
| `cga_dungeon` | Stone-brick perimeter and entrance near (-1536, 10, -2048) |
| `cga_desert_temple` | Partly submerged sandstone structure near (0, 79, -2048) |
| `cga_classical_complex` | South-facing walled Chinese courtyard complex near (7680, 88, 3840); midday view from the inner courtyard toward the two-storey main hall |
| `cga_classical_complex_review` | Four-view complex review: forecourt/paifang, inner-courtyard main hall, south-facing gate and corridors, upper-roof close-up |

These are natural generation views, including sparse underground terrain and
water occlusion; they do not clear terrain or insert display structures.
The automated route `make test-cga-previews-e2e` copies each scene into its own
temporary runtime directory, appends `exit 0`, and checks one capture per
single-view scene and four captures for the review scene. The review also runs
`cga inspect` and `cga visible` before each capture and asserts that the complex
is found and projected on screen. All screenshots, reports, traces and logs are
retained in the printed directories. This checks the capture path; visual
inspection is still needed to judge the resulting geometry.

`cga inspect [RADIUS]` searches the CGA planner in a chunk radius around the
player (default 2, range 1-4), deduplicates planned features, and prints every
feature's ID, grammar version, anchor, base level, scope, size, expanded op
count and grammar budget. The classical complex has a 1500-op budget
(`CGA_CLASSICAL_COMPLEX_OP_BUDGET`); its feature line reports
`over_budget=0` while it remains inside that limit. `cga visible [RADIUS]`
selects the feature whose scope contains the player (preferring the complex,
otherwise the nearest). It expands the feature's fill/carve operations into a
voxel occupancy grid, projects the structure bounds, and casts a 64×36
screen-space grid of rays through the projected bounds. A first solid hit on an
occupied structure voxel is a visible cell; a first hit outside the occupancy
grid is an occluded cell; a miss is an empty cell. The reply includes the
visible screen coverage, fill bounds, `grid=64x36`, `visible_cells`,
`occluded_cells`, `empty_cells` and `visible_fraction`. Coverage is the
sampled visible structure area divided by the whole screen, not an AABB area.
The occupancy applies fill/carve ops with `CgaSortOps`, the same
stage/priority/feature/sequence order used by `CgaEvaluateChunk`, so overwritten
blocks match the final feature state. An occluder that is also an occupied
feature voxel (for example a courtyard tree) is still classified as visible.

For a single-scene run use `scripts/run-scene.sh`, documented under
[build and session](#build-and-session):

```sh
scripts/run-scene.sh cga_classical_complex_review
```

After the four-view review, build the labeled contact
sheet with:

```sh
tests/cga_review_contact_sheet.py ARTIFACTS/screenshots -o build/cga_review.png
```

### Build and session

Build the normal binary first:

```sh
make
```

List built-in scenes with `scripts/run-scene.sh --list` or filter by a literal substring. Listing works without a build or display. To replay a scene, pass its name with or without the `.dsl` suffix.

```sh
scripts/run-scene.sh --list volcano
scripts/run-scene.sh --append-dsl 'assert !geology.enabled' volcano_menu
scripts/run-scene.sh --interactive cga_house
```

For a CPU-only scene, use the runner's `--simulate` option (alias
`--debug-simulate`). On a shared host, the CPU queue sets the terrain worker
limit for each run.

```sh
scripts/run-scene.sh --simulate --trace-frames player_strafe_direction
./dev cpu run --profile simulate -- ./dev scene run --simulate --trace-frames player_strafe_direction
```

The runner accepts `--scene-file`, `--timeout`, `--run-dir`, `--append-dsl`
and either `--trace-frames` or `--no-trace`. Remove `--interactive` and
`--resolution` and run outside GPU leases. Standalone runs can request
`--chunk-workers auto` or 1–8. Inside a CPU lease, omit the option to inherit
the allowance or specify a count within it. The runner rejects `auto` there.
The manifest records `window_mode=simulate`, `backend=none`,
`framebuffer=0x0`, `resolution=none`, `renderer=none` and
`render_environment=none`. The runner checks startup, the DSL exit and
`GAME_SIMULATE stopped` before accepting a run.

The runner links `assets/` into a scratch directory. `--append-dsl` inserts extra lines before the scene's final `exit` and preserves its status. If both inputs specify `exit`, the runner rejects the conflict before launching. When neither specifies one, batch mode adds `exit 0`. Interactive mode keeps explicit exits and adds none.

After launch, inspect `manifest.txt` in the printed run directory. It records `ok`, `failure`, `status`, `capture_count`, `report_count` and `expects_capture`. A `screenshot` statement requires at least one capture. On failure the runner also prints the first DSL errors and the end of `game.log`.

Use `backend`, `framebuffer` and `renderer` from the hidden window to verify the measurement environment. Missing observations are `unknown`. `render_environment` flags known software renderers as `software`. The `hardware` hint requires a reported renderer and a visible DRM render node. Check the full renderer name before comparing timings.

Run it from an active Hyprland/Wayland session. `WAYLAND_DISPLAY` must name a
socket below `XDG_RUNTIME_DIR`, and the session must provide a usable GPU. The
debug runner uses a hidden GPU window by default. The project's graphical smoke test therefore requires the
same session:

```sh
make test-e2e
# Short pause/map/surface/view/look/mouse/ship smoke test:
make test-debug-graphics-e2e
# Independent north/south pole route with 600 input frames:
make test-polar-e2e
```

The command-line and batch-script error contract is covered without a window
by `make test` (the `test-debug-cli` target). Keep `make test-e2e` for tests
that exercise actual frame updates and rendering; it runs both the long
streaming regression and the short graphics-control smoke test.

`make test-polar-e2e` runs `tests/scenes/polar_replay.dsl` at 1920x1080 with a
90-second wall timeout (`POLAR_E2E_TIMEOUT` overrides it). The route checks pole
rebases, canonical weather/ecology coordinates and duplicate chunks, then reports
progress after each of six 100-frame input segments. This preserves the full
600-frame soak while making slow progress visible.

Failed E2E runs retain their temporary runtime directory, trace, replies and
screenshots and print their paths. To retain a successful run, use
`E2E_KEEP_ARTIFACTS=1 make test-e2e` or
`POLAR_E2E_KEEP_ARTIFACTS=1 make test-polar-e2e`. The tests check the existing
Wayland socket and use DSL commands; they do not require `hyprctl`.

Synchronous shell clients should consume a block's terminal `DEBUG_SCRIPT complete`,
`error` or `exit` reply before sending the next block. A `DEBUG_CONTROL` callback reply
alone does not mean the DSL block has completed. The graphical harnesses share
`tests/debug_stdin_protocol.sh`; `make test-debug-stdin-protocol` verifies reply
ordering, expected errors, multiline blocks, deferred captures and timeouts
without opening a window.

## Starting a debug session

### Landform diagnostics

On varied cube-grid Homeworld terrain, `site.*` samples the natural ground at
`world.cube_cell` before edits and weather. Check `site.available` before
reading other fields. Other values are zero or empty when unavailable.
Riverbank grasses and plants on exposed rock use the
same slope and moisture values during generation.

Version 7 and later non-flat Homeworld terrain and supported temperate water
planets support `landform inspect` and
`landform find TYPE RADIUS` (radius 1–16384 surface blocks). Types are `mouth`, `upland`,
`river`, `dry_channel`, `lake`, `wetland`, `floodplain`, `fan`, and `terrace`.
Terraces occur only in version 8 and later worlds. Their search also samples
both valley shoulders at five channel widths. They represent static abandoned
valley floors, not live river migration. `tests/scenes/landform_terrace.dsl`
checks discovery, dry sediment, save/load and captures the default seed.
Inspection prints elevation, water level, watershed/reach IDs, catchment area,
slope, wetness, sediment thickness, material fractions, generation version,
strategy, surface type, body ID, capability bits, latitude, angular velocity,
Coriolis parameter and diagnostic deflection in blocks.
`find` samples a fixed set of atlas vertices, reach centers and banks within
the requested spherical distance; it returns the closest matching candidate,
not an exhaustive search of every voxel. No match is a successful query with
`landform.found == false`. Neither command changes the world or moves the player.
`mouth` selects a wet river sample whose low-resolution downstream cell is at
or below the strategy sea level; `landform.is_mouth` exposes that predicate.
It identifies the last river reach, not necessarily the exact coastline voxel.

DSL fields: `landform.available`, `landform.found`, `landform.position` (last
found safe viewing position in local coordinates), `landform.kind`,
`landform.has_water`, `landform.elevation`, `landform.water_level`,
`landform.area`, `landform.slope`, `landform.wetness`, `landform.sediment`,
and `landform.version`. Surface identity fields are `landform.strategy`,
`landform.surface`, `landform.body`, and `landform.capabilities` (drainage=1,
liquid water=2, sediment=4). Physics fields are `landform.latitude` (radians),
`landform.angular_velocity` (radians/second), `landform.coriolis` (1/second),
`landform.deflection_blocks`, `landform.resolvable_deflection`, and
`landform.coriolis_enabled`. The latter is always false in current versions:
resolvable deflection is diagnostic only. Unsupported dry, lava, ice and gas
worlds report `landform.available == false`. Run
`bash tests/test_landform_planets_e2e.sh` for the planetary save/load replay.

Run `bash tests/test_homeworld_v8_e2e.sh` for three Homeworld spawns, a woodland walk, return travel, face boundaries, view distance, and recovery of a cube cell edit in a fresh process. Both processes capture the same forest after the edit and compare camera and geometry counts. Run `bash tests/test_home_nature_e2e.sh` for clear and rainy shorelines, diving, and underwater plant motion and pause. Both tests use hidden windows and keep the captures in their own directories under `/tmp`.
`make test-landform-quality` checks a fixed physical-profile matrix and numeric
seams. `make test-landform-quality-e2e` captures river mouths/lakes for three
seeds, the date line, a cube-face edge, both poles, and dry-planet pole controls.
The replay warms normal streaming for 180 input frames and explicitly waits
for `player.input_frames == 0` before restoring each camera. It retains twelve
screenshots, capture reports, trace and a Markdown review index in `/tmp`.
Successful DSL/capture checks do not imply visual acceptance; see
[the current quality review](landform-quality.md).
Check availability and found before using the position;
repeat the query after changing worlds. These describe generated terrain,
not subsequent player edits or simulated fluid levels.

```text
landform find river 4096
assert landform.found
let river = landform.position
teleport ${river.x} ${river.y} ${river.z} 0 -0.6
landform inspect
```

There are two entry points:

```sh
build/normal/voxelcraft --debug-stdin
build/normal/voxelcraft --debug-script PATH --debug-stdin --debug-on-demand
build/normal/voxelcraft --debug-script PATH
build/normal/voxelcraft --debug-script=PATH
build/normal/voxelcraft --debug-resolution 1920x1080 --debug-script PATH
build/normal/voxelcraft --chunk-workers auto --debug-script PATH
build/normal/voxelcraft --plugin-dir build/normal/plugins --debug-script PATH
```

Run `voxelcraft --help` to list command-line options without opening a window.

`--debug-script` accepts exactly one readable file. A missing path, an empty
path, a path that is too long, or a repeated option is a startup error. The
file is loaded before the first frame. `--debug-stdin` reads complete DSL
blocks from standard input. The options can be combined; the file is loaded
first and stdin is then available.

Add `--debug-on-demand` once to keep a hidden or simulation stdin session open between
requests. An initial script can set up a world and camera. Omit `exit` in
that file, wait for `DEBUG_SCRIPT complete`, then submit one block at a time.
Pending waits, screenshots and stream audits run to completion. Between
blocks the main thread sleeps until more input arrives. An unfinished line
or open `repeat` block costs no frames while idle. Existing worker jobs may
finish. World state, DSL variables and any loaded GPU resources stay live.

Active steps use the usual 1/60 second debug interval. Idle wall time adds
no simulation steps. Two consecutive single-line `status` blocks normally
differ by two `debug_frame` counts, one for the command and one for its
completion. Use `wait frames` or `wait until` to advance loading explicitly.
For every `screenshot`, require `DEBUG_CONTROL capture ok` with both paths
as well as the terminal block reply. A failed write can still leave the
script itself complete. Send `exit 0` or close stdin to end the session.

The option requires `--debug-stdin`. Combining it with `--debug-visible`,
`--perf`, `--perf-report` or `--perf-baseline` exits with code 2. Use fresh
processes for cold starts, save recovery and performance comparisons. To
check pause and resume on a real GPU, run
`bash tests/test_debug_on_demand_e2e.sh build/normal/voxelcraft`.

With a hidden `--debug-stdin --debug-on-demand` renderer, add
`--debug-idle-png` once to let another process use the GPU during PNG
compression. Simulation sessions reject this flag. Send one block at a
time. For a successful single-shot stdin block, expect these replies in order.

```text
DEBUG_CONTROL screenshot scheduled
DEBUG_SCRIPT complete source=stdin
DEBUG_CONTROL capture cpu png=PATH
DEBUG_CONTROL capture ok png=PATH report=REPORT
```

The game reads back the pixels and copies the report fields on the
capture frame. It finishes the remaining script frames and deferred work
before sending `capture cpu` at the idle boundary. At this point a client
can release its GPU lock. Wait for `capture ok` with the same PNG path
before reading files or submitting more work. Treat a partial or error
reply as a failed capture. The initial script, earlier screenshots in one
block and pending shots on script error or exit finish synchronously.
Check the handoff, multi-shot ordering and error recovery with
`bash tests/test_debug_on_demand_e2e.sh build/normal/voxelcraft --debug-idle-png`.

`--debug-resolution WIDTHxHEIGHT` sets the initial window size before the
first frame; the `--debug-resolution=WIDTHxHEIGHT` form is equivalent. Width
must be 320-7,680 pixels and height 240-4,320 pixels. A missing, malformed,
out-of-range, or repeated resolution option is a startup error with exit code
2. The option only controls window creation and does not enable the DSL by
itself.

`--chunk-workers auto|1-8` controls the surface terrain and mesh worker pool.
`auto` is the default and uses half of the online logical CPUs, clamped to
1-8 workers so rendering, audio, and the compositor retain CPU time. An
explicit count is useful for low-power systems and repeatable comparisons.
Without this option, the saved `Chunk workers` pause-menu setting is used.
Supplying the option, including `--chunk-workers auto`, locks that menu row
for the session so deterministic debug and performance runs cannot be changed
accidentally. Menu changes are coalesced while paused and applied at the next
safe frame boundary after the pause menu closes.

### Multicore tuning recipe

Use the same DSL script for each worker count. This keeps the world seed,
starting position, stream wait, and frame schedule identical while only the
worker-pool request changes:

```sh
cat >/tmp/chunk-workers.dsl <<'DSL'
assert game.screen == "start"
start
wait until game.screen == "playing" timeout 7200
teleport 0 96 0 3.141593 -0.25
stream wait 600
assert stream.surface_ready
assert stream.audit_complete
assert stream.workers_started > 0
status
screenshot
exit 0
DSL

for workers in auto 2 4; do
  build/normal/voxelcraft \
    --chunk-workers "$workers" \
    --debug-trace "/tmp/chunk-workers-$workers.jsonl" \
    --debug-script /tmp/chunk-workers.dsl
done
```

The startup `status` reply ends with `chunk_workers=configured,started,active`.
For a run with `--chunk-workers 4`, all three values should settle at `4,4,0`
after the stream wait; `auto` reports the detected worker count instead. A
nonzero `active` value in a trace sample means generation or meshing was still
using a worker at that frame, not that the configured pool was resized.

`--plugin-dir DIRECTORY` loads optional `.so` extensions after the window is
created. Files are validated and activated in deterministic priority/id order;
an unreadable directory, duplicate id, ABI mismatch, or callback rejection
ends startup with exit code `2`. The option is independent of the DSL and can
be combined with either debug entry point.

Compare the final trace samples with `jq`:

```sh
for workers in auto 2 4; do
  printf '%s ' "$workers"
  jq -r 'select(.stream != null) |
    [.stream.pending_gen, .stream.pending_mesh,
     .stream.generation_cpu_ms, .stream.mesh_cpu_ms,
     .timing.streaming_main_cpu_ms] | @tsv' \
    "/tmp/chunk-workers-$workers.jsonl" | tail -1
done
```

The columns are pending generation jobs, pending mesh jobs, cumulative
generation CPU time, cumulative mesh CPU time, and main-thread streaming CPU
time. Use the same `stream wait` timeout and compare several runs; lower worker
counts can be preferable when the last column or compositor responsiveness is
the limiting factor. Do not compare a run that failed `stream.surface_ready` or
that was started with a different seed/teleport position.

Every enabled run disables autosave and uses a fixed 1/60 second debug step. On
startup the process writes a readiness line. The `commands=` list is generated
by `DebugControlCommandGroups()` and lists parser groups. The active mode
and screen determine which commands can run. `make docs-probe` checks the
graphical session example below.

```text
DEBUG_CONTROL ready mode=dsl plugins=0 commands=start,terrain,screenshot,status,pause,hud,world,stream,save,load,map,surface,marker,teleport,look,input,mouse,ui,ship,view,photo,render,fluid,water,weather,geology,landform,cga,evolution,cell,block,flora statements=let,assert,wait,repeat,exit
```

`--debug-trace [PATH]` can be combined with either debug entry point. Omitting
`PATH` selects the default trace location; an explicitly empty path or a path
of 512 bytes or longer is a startup error (exit code `2`) before a window is
created. A trace open, write or close failure turns a successful run into exit
code `1` in both modes. An existing nonzero script exit code takes precedence.
Unless `--no-trace` is set, `scripts/run-scene.sh` checks the trace path in
the startup log and the newline-terminated `start` and `stop` records.
It distinguishes `exit 124` from a timeout using the script exit and debug
control shutdown messages.

JSONL records include monotonic wall time as `elapsed_real_ms` and process CPU time
as `elapsed_cpu_ms`. `elapsed_main_cpu_ms` isolates the main game/render
thread from background generation and meshing. Comparing their deltas
distinguishes game work from display waits and frame limiting. Graphical samples
also split the current frame's main-thread work into `timing.update_main_cpu_ms`
and `timing.render_main_cpu_ms`. The update value is further divided into
`simulation_main_cpu_ms`, `streaming_main_cpu_ms`,
`interaction_main_cpu_ms`, and `environment_main_cpu_ms`.
Environment timing is further split into `astronomy_main_cpu_ms`,
`ecology_main_cpu_ms`, `sky_main_cpu_ms`, `water_main_cpu_ms`,
`environment_sample_main_cpu_ms`, and `environment_present_main_cpu_ms`.
The ecology value is split into `ecology_prepare_main_cpu_ms`,
`ecology_step_main_cpu_ms`, `flora_visuals_main_cpu_ms`, and
`entities_main_cpu_ms`; `simulation_steps` reports the number of fixed
simulation steps executed for that frame. Each sample's `stream` object also exposes cumulative
`generation_cpu_ms`, `mesh_cpu_ms`, and `upload_cpu_ms`, plus
`max_upload_cpu_ms`, so a main-thread streaming spike can be separated from
background terrain and mesh work.
Add `--debug-trace-frames` when a sample is needed for every playing frame;
the option also enables tracing and uses the default trace path unless
`--debug-trace PATH` is supplied. Graphical frame records add
`timing.world_submit_main_cpu_ms`, `timing.shadow_main_cpu_ms`, and the CPU and
wall portions of `EndDrawing`. The `render` object reports the Raylib frame
interval, render dimensions, effective render distance, world candidate and
draw counters, and a nonblocking GPU world-pass query. `gpu_frame` identifies
the frame that produced `gpu_world_ms`, because GPU results can arrive a few
frames after submission. `visible_sections` counts instrumented visible
sections, not all chunks in the distance radius. On Varied Homeworld, the
renderer extends the horizon beyond the local chunks with a separate terrain
mesh. This mesh contributes no streamed sections. Other surface modes fade
the terrain into fog at the configured boundary. Space keeps its own visibility.

With `--debug-trace-frames` each sample has two more objects. `flight` records
`driving`, `inside_solid`, `travelled` in metres, `contacts` and `waits`. The
camera test uses the same position and solid query as a screenshot. Travel,
contacts and waits restart when a pilot boards. `coverage` uses the names and
values of the corresponding `render.coverage.*` screenshot fields. Match the
two by `frame_sequence`. The trace's own `frame` counts playing frames.

For each flight frame compare `live_requested` with `live_local` plus
`live_backup` plus `live_pending`. Track `live_missing`, `live_duplicates`,
`far_missing` and `monument_missing` separately. A pending tile, or a section
awaiting the target LOD, can still have a visible replacement.
`target_missing_sections` covers scheduled sections. The main view has a
separate `main_target_lod_missing_sections` count. See the
[continuous island flight](visual/planet-shelf-flight.dsl) and its
[frame check](../tests/test_planet_flight_trace_e2e.py).

The `ecology_population` object splits the active-region update into key
preparation, storage admission, working-set construction, environment sampling,
population/evolution preparation, migration, and commit CPU time. It also
reports the speculative worker queue (`jobs_submitted`, `jobs_committed`,
`jobs_discarded`, and `synchronous_batches`) and its worker CPU time. A
successful prefetch makes the next step's main-thread sample and preparation
time near zero; validation rejects a job when the live records, world epoch,
seed, profile, or edit revision changed.

### Simulation ticks and ecology waits

Trace `start` and `sample` records identify `mode` as `simulate` or `render`.
Simulation-only samples retain gameplay, CPU streaming and simulation timing.
`render` and `target.invisible` are `null`, as is `coverage` with
`--debug-trace-frames`. `sky_main_cpu_ms` still measures sky calculations.
Timing fields for drawing, shadow work, presentation and `EndDrawing` are omitted. Empty
mesh queues and vertex counts in this mode do not establish visual readiness.

Read the `simulation` object on each sample to distinguish a stopped game
clock from a slow renderer. Both graphical play and `--debug-simulate` wait
for collision data before the first step at spawn. Uncapped simulations
also wait if the player's collision volume becomes unavailable in transit.
While `pause_reason` is `terrain_arrival`, terrain
streaming and `debug.frame` advance but `debug.simulation_tick` stays
fixed. Schedule movement against completed ticks to avoid counting those
loading frames as travel time.

| Field | Meaning |
|---|---|
| `tick` | Completed fixed steps, also available as `debug.simulation_tick` in the DSL. |
| `elapsed_seconds` | World clock after the update, including explicit `evolution advance` jumps. |
| `pause_reason` | First reason the update stopped, checked in order from `photo`, `photo_return`, `paused`, `album`, `import`, `landing`, `biology_atlas`, `inventory`, `map`, `terrain_arrival` to `ecology`. `none` means no pause, even if the accumulator contained less than one step. |
| `ecology_wait_frames` | Cumulative update frames in this trace blocked on ecology. A user pause takes priority even while catch-up remains pending. |
| `catchup_pending` | Readiness flag at sample time, also exposed as `ecology.catchup_pending`. |
| `post_motion_pending_steps` | Steps in this frame whose active regions were still catching up after player motion. A step can complete before the next frame waits on ecology. |

`render.paused` observes the state after drawing and can differ from the
decision at update time. `ecology_population.batch_count` describes the most
recent population call. Use `simulation.pause_reason` to count blocked frames.
`player.input_frames` records remaining scripted input. An ecology wait
preserves the count. Once walking is allowed again, the first active step
consumes one pending input frame. Frame traces also
include `flight.mode`, `flight.speed`, `flight.fuel` and `flight.input_frames`,
matching the corresponding `ship.*` fields.

`docs/visual/planet-ecology-return.dsl` ages one side of a region boundary,
checks an explicit pause, and flies back across the boundary. Run it with
`--debug-trace-frames` in either mode and validate the directory containing
`game.log` and `trace.jsonl` with
`python3 tests/test_planet_ecology_return_e2e.py RUN_DIR`.

### Comparing physics with and without rendering

`docs/visual/planet-simulation-flight.dsl` checks walking, two drainage
basins and a ship hull striking a ledge. `docs/visual/planet-ecology-return.dsl`
checks a return to a region after its population has aged. For each scene
run the unmodified script twice with the same binary and worker count.
The second run requires a hardware renderer and a Wayland session.

```sh
runs=$(mktemp -d)
for name in planet-simulation-flight planet-ecology-return; do
    scene="docs/visual/$name.dsl"
    cpu="$runs/$name-cpu"
    gpu="$runs/$name-gpu"
    env -u DISPLAY -u WAYLAND_DISPLAY scripts/run-scene.sh --simulate \
        --chunk-workers 2 --trace-frames --scene-file "$scene" --run-dir "$cpu" --timeout 600
    ./dev gpu run --mode exclusive -- scripts/run-scene.sh \
        --chunk-workers 2 --trace-frames --scene-file "$scene" --run-dir "$gpu" --timeout 600
    python3 -B tests/test_simulation_parity.py "$cpu" "$gpu"
    python3 -B tests/test_simulation_parity_controls.py "$cpu" "$gpu"
done
```

Keep `game.log`, `manifest.txt`, `scene.dsl` and `trace.jsonl` in each run
folder. The first check compares command results and every completed tick at
trace precision, including motion, input, fuel, collisions, water and ecology.
Loading frames, draw counters and wall times may differ. The second check
alters temporary copies to verify that the comparison catches corrupt traces
and diverging state. Both checks run offline and print JSON.

## Process and stdin lifetime

The final top-level statement determines whether a file is a batch:

| Source | Completion | Process behavior |
| --- | --- | --- |
| `--debug-script` file whose final statement is not `exit` | normal completion or DSL error | With `--debug-stdin`, the next block can be submitted. A visible session stays open. A hidden script without stdin exits with code 0 on completion or 3 on DSL error. |
| `--debug-script` file whose final top-level statement is `exit` | `exit N` | The process exits with code `N` and does not hand off to stdin. |
| batch file with a parse/runtime/command/assert/wait failure | error | The process exits with code `3`. |
| stdin block ending in `exit [N]` | `exit N` | The process exits with code `N`. |
| stdin block with a syntax, assertion, timeout, or command failure | error | The current block is discarded, an error is reported, and the game remains running. |

`exit` is only valid at the top level and must be the final top-level
statement. `exit` with no expression means `exit 0`. `quit` is deliberately
rejected by the DSL; use `exit` so the exit code and batch semantics are
explicit. Invalid script options and unreadable script files fail startup with
exit code `2`.

Hidden stdin sessions exit at EOF (code 3 for an unterminated block).
Simulation sessions follow the same lifetime rules. If a simulation stdin
session reported a DSL error, EOF preserves code 3 even after a subsequent
block succeeds. A client that recovered can send `exit N` to choose its
final status.
When stdin is used, send one source line at a time. A `repeat` block remains
buffered until its matching `}` arrives. Closing stdin while a block is still
open reports an unterminated block; it does not silently execute a partial
script. The accumulated stdin block is limited to 16 KiB and individual input
lines to the debug control buffer size (2047 bytes of text).

## Offline checks

Search the field catalog with `./dev dsl fields stream.surface`. Run `./dev dsl editor` to generate a standalone VS Code extension in a new directory. The generator prints the path and leaves editor settings untouched. Start an extension development window from the checkout with `code --extensionDevelopmentPath="$(./dev dsl editor)" .` and open a `.dsl` file. The extension offers highlighting, snippets, command and field completion and field descriptions on hover. Regenerate after command or field changes.

Run `./dev dsl check` to scan `tests/scenes` and `docs/visual`, or pass files and directories. A C compiler builds the engine parser in a temporary directory. The checker validates syntax, literal command arguments, literal frame and count limits, duplicate declarations and field names against the documented and context-specific names. It checks names in source order, including skipped branches. Interpolation expressions are parsed, but final expanded arguments, runtime availability and computed values require a live replay.

`./dev scene run volcano_menu --trace-frames` enables per-frame sampling in the isolated runner. Open the file printed by `./dev trace latest` to inspect sample values and captures. See the [developer CLI](development.md#developer-cli) for comparisons and reproduction bundles.

For repeated camera checks, [Debug View](development.md#debug-view) runs `--debug-script start.dsl --debug-stdin --debug-on-demand` in a shared hidden session. `./dev debug-view capture ring` and the local panel send the same bounded configuration. The server wraps each generated sequence in one `repeat 1` block. It requires both a terminal `DEBUG_SCRIPT complete` reply and a matching `DEBUG_CONTROL capture ok` pair before accepting the next request. Use a separate script for arbitrary DSL, seed changes or save-file checks.

## Source layout and statements

Source is line-oriented. Blank lines and lines whose first non-whitespace
character is `#` are ignored. A trailing semicolon is optional on every
statement. Inline comments are not special, so put comments on their own lines.
Commands occupy one line. A `repeat` body uses a brace on the `repeat` line and
a matching `}` line:

```text
repeat 2 {
  water debug on
  water debug off
}
```

The available statements are:

```text
let NAME = EXPRESSION
assert EXPRESSION
wait frames EXPRESSION
wait until EXPRESSION timeout EXPRESSION
repeat EXPRESSION {
  ...statements...
}
exit [EXPRESSION]
COMMAND [with ${EXPRESSION} interpolation]
```

`let` values are immutable. A name cannot be defined twice, including across
successive stdin blocks: the DSL environment belongs to the process and is
kept when a block completes. Use a new name or restart the process.

Use `wait frames N` for a fixed delay, including while gameplay is paused. The executor evaluates `N` once on entry and skips the next `N` debug steps. The next statement runs at step `F + N + 1` when the wait starts at `F`. The count must be an integer from 1 to 36,000. For a readiness check, use `wait until` so the script can resume as soon as the condition holds.

```text
let interval = 30
repeat 2 {
  wait frames interval * 2
  screenshot
}
```

`assert` and `wait until` require a boolean expression. `wait until` evaluates
its condition once per debug frame and requires an integer timeout from 1 to
36,000 frames. A timeout is a DSL error. `repeat` requires an integer count from
0 to 3,600; zero skips the body. Nested repeats are limited to 32 levels. The
executor also limits a script to 1,000,000 executed statements.

## Values and expressions

The value types are:

* numbers: finite double-precision literals;
* booleans: `true` and `false`;
* strings: double-quoted, with `\\`, `\"`, `\n`, `\r`, and `\t` escapes;
* vectors: `[x, y, z]` or `vec3(x, y, z)`.

Vector components are accessed as `.x`, `.y`, and `.z`, for example
`player.position.y` or `origin.x`. Qualified runtime names such as
`world.dimension` are resolved as one name before an optional vector field.

Operators are listed from lowest to highest precedence:

```text
or, ||
and, &&
==, !=
<, <=, >, >=
+ , -
* , /, %
unary !, not, +, -
```

The spaces in the `+ , -` and `* , /, %` rows are only for readability; use
ordinary operators such as `a + b` and `a * b`. `and`/`&&` and `or`/`||` are
short-circuiting. Equality requires both operands to have the same type;
ordered comparisons require numbers. Numeric arithmetic supports numbers,
vector plus/minus vector, vector times scalar (in either order), and vector
divided by scalar. Division or remainder by zero, non-finite results, and
invalid type combinations are errors. Parentheses may group any expression;
expression nesting is limited to 64 levels.

A closing brace inside a quoted string is part of that string. The expanded command, including all substitutions, can contain at most 1023 bytes. Command interpolation formats the result as follows:

```text
teleport ${origin.x} ${origin.y} ${origin.z} 3.141593 -0.25
marker add ${origin.x} ${origin.z} cyan seed-${world.seed}
```

Booleans format as `true`/`false`, numbers use a precise decimal form, strings
are inserted as-is, and vectors use `[x,y,z]`. The expanded command is limited
to 1,023 bytes. An undefined name, type error, or unterminated `${...}` aborts
the current DSL block.

## Runtime namespaces

Runtime values are sampled when an expression is evaluated:

| Name | Type | Meaning |
| --- | --- | --- |
| `game.screen` | string | `"start"` or `"playing"` |
| `game.paused` | bool | Whether the pause menu is open |
| `debug.frame` | number | Monotonic debug-frame index; useful for waiting out compositor window-size settling |
| `debug.simulate` | bool | True in a `--debug-simulate` session. |
| `debug.simulation_tick` | number | Completed fixed simulation steps. Pauses, terrain waits and ecology catch-up hold this counter. |
| `ui.pointer_x`, `ui.pointer_y` | number | Pointer position used by the latest start-screen UI frame |
| `ui.pointer_injected` | bool | Whether that pointer came from `ui click` instead of the physical mouse |
| `ui.start_hovered`, `ui.start_pressed` | bool | Whether the latest start-screen frame hit the Start button and injected or received a primary press there |
| `ui.start_center_x`, `ui.start_center_y` | number | Center of the Start button from the same layout used by hit testing and drawing |
| `ui.import_open` | bool | Whether the image-import dialog is open |
| `ui.import_max_blocks`, `ui.import_relief` | number, bool | Current import precision limit and relief-mode toggle |
| `ui.import_plus_center_x`, `ui.import_plus_center_y` | number | Center of the import dialog's precision `+` button |
| `ui.import_minus_center_x`, `ui.import_minus_center_y` | number | Center of the import dialog's precision `-` button |
| `ui.import_input_center_x`, `ui.import_input_center_y` | number | Center of the import dialog's path input |
| `ui.screen_width`, `ui.screen_height` | number | Raylib screen dimensions used by UI layout |
| `ui.render_width`, `ui.render_height` | number | Raylib render-target dimensions |
| `ui.scale_x`, `ui.scale_y` | number | Raylib window DPI scale |
| `world.seed` | number | Current world seed (default `1448040515`; override with `world seed SEED` before `start`) |
| `world.dimension` | string | Current dimension name |
| `world.surface_topology` | string | `cube-grid` for Homeworld (including after `surface debug home`), `legacy-map` for planets, and `none` outside surface dimensions |
| `world.surface_topology_version` | number | `2` for `cube-grid`, `1` for `legacy-map`, `0` for no active surface |
| `world.map_slice` | string | Regional chart selection. One of `closed`, `surface`, `island`, `upper`, `lower` |
| `world.map_view` | vec3 | Current chart center X, center Z and north-south span, all in map units. Zero vector when closed |
| `world.map_zooming` | bool | A wheel, keyboard or button zoom is in progress |
| `world.map_relief` | bool | The regional chart is in the oblique 3D view |
| `world.map_azimuth`, `world.map_tilt` | number | Relief camera angles in degrees. Azimuth rotates the map clockwise, tilt measures elevation above the horizon |
| `world.map_rasters`, `world.map_projections` | number | Since the chart opened, counts of complete 64×64 terrain samples and 3D image rebuilds. Both reset to zero on close |
| `world.map_focus`, `world.map_target` | vec3 | Screen X and Y of the survey pin or center, and of the active navigation marker. Z is 2 on the flat chart or a visible mesh, 1 behind relief and 0 in a gap. `(-1,-1,-1)` means off chart, no target or closed. Wait for a drawn frame after changing view |
| `world.map_contours` | number | Number of contour segments enabled on the chart. Zero when hidden or closed |
| `world.map_interval` | number | Contour interval in meters for the selected terrain raster. Zero if there are no isolines |
| `world.map_point` | vec3 | Survey pin or map center as `(face, u, v)`, or `(-1, -1, -1)` with the map closed |
| `world.map_present` | bool | The selected chart has terrain at this point. False for a missing layer or a closed map |
| `world.map_span` | vec3 | Half-open radial interval `(low, waterEnd, high)`, or zeroes for the surface, absent layers and a closed map |
| `world.map_shaft` | bool | This cave interval connects the upper and lower passages |
| `world.map_geology` | bool | The regional chart has its geology sidebar open |
| `world.map_sampled` | bool | A natural core sample is available at this point, layer and depth. Without a sample, the next four rows report `none` for the block, `0` for its radial cell and `-1` for the remaining numbers |
| `world.map_depth`, `world.map_sample_y` | number | Depth in metres from the selected bed (0–64) and absolute radial cell of the sample |
| `world.map_sample` | string | Generated block name at the selected depth, including air or water |
| `world.map_density`, `world.map_hardness` | number | Selected material's bulk density in kg/m³ and resistance to cutting from 0 to 1 |
| `world.map_moisture` | number | Long-term near-surface moisture at the survey pin or chart center, from 0 to 1, independent of sample depth |
| `world.cube_cell` | vec3 | Player cell `(face, u, v)` from the spherical position, or `(-1, -1, -1)` off the cube grid. Use `player.position.y` for radial height. |
| `world.surface_body` | number | Canonical ID of the active solid body |
| `world.monument_count` | number | Number of surveyed relic sites on the current surface |
| `world.monument_kind` | string | Kind of the site whose deck centre is closest to the player, or `none` |
| `world.monument_key` | number | Seeded site identifier for comparisons within this world |
| `world.monument_span`, `world.monument_datum` | number | Site width and radial height of the deck centre in metres |
| `world.monument_local` | vec3 | Player position in the nearest site's frame. Numeric fields return zero when no survey exists |
| `world.longitude` | number | Canonical longitude in radians |
| `world.latitude` | number | Canonical latitude in radians |
| `world.north_sign` | number | Current map chart's north tangent sign (`1` or `-1`) |
| `world.canonical_position` | vec3 | Player position with canonical surface X/Z coordinates |
| `world.loaded_canonical_chunks` | number | Unique loaded chunks on the active surface body |
| `world.duplicate_canonical_chunks` | number | Loaded chunks that duplicate an earlier canonical identity |
| `world.longitude_alias` | bool | Whole-longitude aliases resolve to the player's canonical cell |
| `world.north_pole_alias` | bool | North-pole reflection aliases resolve to the player's canonical cell |
| `world.south_pole_alias` | bool | South-pole reflection aliases resolve to the player's canonical cell |
| `world.last_rebase` | bool | A surface rebase has occurred since the current world reset |
| `world.last_rebase_from` | vec3 | Pre-rebase map X/Z, represented as `[x,0,z]` |
| `world.last_rebase_to` | vec3 | Canonical post-rebase map X/Z, represented as `[x,0,z]` |
| `world.last_rebase_north_sign` | number | North tangent sign used by the latest rebase, or `0` before one |
| `world.rebase_count` | number | Monotonic surface rebase sequence since the current world reset |
| `site.available` | bool | The natural ground at the player's cube cell can be sampled |
| `site.ground_y` | number | Radial coordinate of the natural ground |
| `site.ground`, `site.below` | string | Block names at the ground and eight metres below it. The deeper block can be air in a cave |
| `site.watershed` | number | Drainage basin identifier |
| `site.catchment` | number | Upstream drainage area in m² |
| `site.slope` | number | Steepest absolute rise per metre to a cardinal neighbour, using unrounded heights and spherical cell spacing |
| `site.moisture` | number | Long-term moisture from 0 to 1, accounting for substrate, slope and drainage |
| `weather.canonical_cell` | vec3 | Canonical spherical weather sample cell (Y is the player Y) |
| `ecology.canonical_cell` | vec3 | Canonical spherical ecology cell (Y is the player Y) |
| `ecology.region_x`, `ecology.region_z` | number | Canonical 64-block ecology population region coordinates |
| `ecology.hot_regions`, `ecology.cold_regions`, `ecology.stored_regions` | number | Resident, evicted and total retained regional records; reading these fields does not activate or advance regions |
| `ecology.storage_bytes`, `ecology.storage_limit`, `ecology.failed_admissions` | number | Allocated regional storage bytes, total record limit and failed admissions (existing history is retained on failure) |
| `ecology.catchup_pending` | bool | Regional catch-up is pending; local simulation and edits wait for committed regional state |
| `evolution.region_available` | bool | Whether the current playing surface has a readable regional evolution snapshot |
| `evolution.lineage_count` | number | Active bounded lineages in the current ecology region (0 when unavailable) |
| `evolution.bootstrap_generation` | number | Regional evolution bootstrap generation, bounded to 24 (0 when unavailable) |
| `evolution.bootstrap_complete` | bool | Whether regional evolution bootstrap has reached generation 24 |
| `evolution.herbivore_density`, `evolution.omnivore_density`, `evolution.carnivore_density` | number | Current regional fauna density split by trophic class (0 when unavailable) |
| `player.position` | vec3 | Player world position |
| `scope.active`, `scope.hint` | bool | Telescope in use, or an unidentified signal close to the unaided line of sight |
| `scope.fov` | number | Current render camera's vertical field of view in degrees |
| `scope.signal`, `scope.locked` | bool | A signal reaches the open scope, and the aim is within 1.5 degrees, respectively |
| `scope.kind` | string | Kind of the selected signal, or `none` |
| `scope.key`, `scope.range` | number | Site key and great-circle ground range in metres. Both return zero without a signal |
| `scope.pins`, `scope.target` | number | Homeworld marker count and selected map marker ID, zero if unselected |
| `player.yaw`, `player.pitch` | number | Player view angles in radians. On load the heading wraps into the interval from −π to π |
| `camera.photo` | bool | Detached Homeworld camera active. The simulation clock is held while photographing. |
| `camera.returning` | bool | Waiting for the player's surface after leaving photography. |
| `camera.position` | vec3 | Rendered eye in the player's current map frame, with altitude in metres. |
| `camera.fov`, `camera.speed` | number | Vertical field of view in degrees and base photo speed in m/s (zero outside photo mode). |
| `camera.light`, `camera.fog`, `camera.exposure` | number | Direct light multiplier, extra optical depth per km and exposure compensation in stops. Neutral values are 1, 0 and 0 outside photo mode. |
| `camera.hud_visible` | bool | Whether the normal HUD layer is enabled. |
| `camera.surface_ready` | bool | No missing local terrain around the rendered eye. Above the voxel ceiling the local check is vacuous. Check far and live coverage separately. |
| `camera.inside_solid` | bool | Same camera collision query as the screenshot report. Wait for local streaming before checking a new location. |
| `player.velocity` | vec3 | Player velocity |
| `player.input_frames` | number | Remaining scripted player-input frames |
| `interaction.mouse_left_mesh_ready` | bool | The latest scripted left-click block edit has reached the uploaded section mesh |
| `interaction.mouse_left_press_frame` | number | Debug frame that queued the latest scripted left click |
| `interaction.mouse_left_handle_frame` | number | Debug frame that consumed the latest scripted left click |
| `interaction.mouse_left_set_block_frame` | number | Debug frame that committed the latest scripted block removal |
| `interaction.mouse_left_mesh_frame` | number | Debug frame that observed the rebuilt section mesh uploaded |
| `perf.enabled` | bool | Performance collection is enabled |
| `perf.route_complete` | bool | Warmup and frame sampling are complete |
| `perf.report_written` | bool | The performance report has been written |
| `perf.report_passed` | bool | The written report passed its configured baseline |
| `water.feet_submerged` | bool | Feet are in water |
| `water.body_submerged` | bool | Body is in water |
| `water.eyes_submerged` | bool | Eyes are in water |
| `water.surface_y` | number | Local water surface height |
| `stream.surface_ready` | bool | No missing surface chunks around the player |
| `stream.legacy_chunks`, `stream.cube_chunks` | number | Loaded surface chunks in each runtime topology; a cube world must report zero legacy chunks |
| `stream.missing_surface_chunks` | number | Missing surface chunk count, or `-1` outside play |
| `stream.cube.active` | bool | Whether cube coverage currently drives streaming; false under the legacy grid |
| `stream.cube.available` | bool | Whether a successful cube coverage observation exists |
| `stream.cube.observation_sequence` | number | Monotonic identity of the latest successful coverage observation |
| `stream.cube.requested` | number | Columns requested by the latest cube coverage update |
| `stream.cube.admitted` | number | Columns admitted under the 625-slot physical cap |
| `stream.cube.ready` | number | Admitted columns whose terrain column is loaded |
| `stream.cube.pending` | number | Admitted columns still generating |
| `stream.cube.missing` | number | Admitted columns not submitted or unavailable |
| `stream.cube.saturated` | bool | Latest request exceeded the admission cap; never treat this as full coverage |
| `stream.cube.submitted` | number | Column and nearby collision-section jobs submitted by the latest update |
| `stream.cube.released` | number | Columns evicted by the latest update |
| `stream.cube.duplicates` | number | Admitted columns already backed by a current-generation resident when the latest update was planned |
| `stream.cube.stale` | number | Old-generation cube columns evicted before the latest update scheduled replacement work |
| `stream.cube.target_lod_ready` | number | Admitted cube columns whose materialized sections are all ready at their target LOD |
| `stream.cube.target_lod_missing_sections` | number | Materialized sections in admitted cube columns that are not ready at target LOD |
| `stream.cube.local_terrain_ready` | bool | No local surface terrain chunks are missing; collision/terrain readiness only |
| `stream.cube.visual_ready` | bool | Conservative local mesh-readiness evidence; not a full viewport, occlusion or draw-coverage certificate |
| `stream.audit_complete` | bool | No stream audit or stream wait is active |
| `stream.chunks.status` | string | `valid` when the copied chunk snapshot is available, otherwise `unavailable` |
| `stream.chunks.capture_sequence` | number | Monotonic chunk-module snapshot sequence for the current process |
| `stream.chunks.capture_id` | number | Shared diagnostics observation ID for the current snapshot |
| `stream.chunks.frame_id` | number | Game frame associated with the current snapshot, or `0` when unavailable |
| `stream.chunks.simulation_tick` | number | Simulation tick associated with the current snapshot, or `0` when unavailable |
| `stream.chunks.world_generation` | number | World context generation associated with the current snapshot, or `0` when unavailable |
| `stream.chunks.blocked_reason` | string | Current queue state: `none`, `generation_pending`, `mesh_pending`, `generation_queue_full`, `mesh_queue_full`, `generation_workers_unavailable`, `mesh_workers_unavailable`, `generation_apply_pending`, or `mesh_upload_pending` |
| `stream.chunks.last_event_reason`, `stream.chunks.last_event_sequence` | string, number | Last scheduler event and its sequence, retained after work completes; resets with streaming stats |
| `stream.chunks.last_event_time_ms` | number | Event's monotonic process-clock time in milliseconds, or zero before any event |
| `stream.chunks.last_event_has_location`, `stream.chunks.last_event_has_section` | bool | Whether the event identifies a chunk and an individual vertical section |
| `stream.chunks.last_event_location` | vec3 | Chunk X, section Y, chunk Z; check the location/section flags before interpreting coordinates |
| `stream.chunks.blocked_reason_sequence` | number | Deprecated alias of `last_event_sequence`; does not identify the current queue state |
| `stream.chunks.completed_generation_jobs`, `stream.chunks.completed_mesh_jobs` | number | Completed jobs waiting for main-thread application or upload |
| `stream.chunks.lod_consistency` | string | `not_captured` for base snapshots, or `consistent` when LOD counters were copied under the scheduler lock |
| `stream.chunks.active_chunks` | number | Active chunks copied into the current snapshot |
| `stream.chunks.pending_generation_jobs`, `stream.chunks.pending_mesh_jobs` | number | Generation and mesh jobs observed in the current snapshot |
| `stream.chunks.focus_chunk_loaded` | bool | Whether the streaming focus chunk was loaded at capture time |
| `stream.chunks.generation_submitted`, `stream.chunks.generation_completed` | number | Cumulative generation jobs in the current snapshot |
| `stream.chunks.mesh_submitted`, `stream.chunks.mesh_completed` | number | Cumulative mesh jobs in the current snapshot |
| `stream.chunks.upload_budget_deferrals` | number | Cumulative mesh uploads deferred by the frame budget |
| `stream.lod_coarse_allowed` | bool | Coarse chunk LODs are allowed in the current world state |
| `stream.lod_target_changes` | number | Cumulative chunk target LOD changes since the current world reset |
| `stream.lod_target_exact`, `stream.lod_target_half`, `stream.lod_target_quarter` | number | Loaded chunks targeting exact, half-resolution, or quarter-resolution meshes |
| `stream.lod_active_exact`, `stream.lod_active_half`, `stream.lod_active_quarter` | number | Loaded chunks currently rendering exact, half-resolution, or quarter-resolution meshes |
| `stream.lod_ready_exact_sections`, `stream.lod_ready_half_sections`, `stream.lod_ready_quarter_sections` | number | Section mesh caches ready for the current data version at each LOD |
| `stream.lod_target_missing_sections` | number | Materialized loaded sections not ready at their chunk's target LOD |
| `stream.lod_proxy_flora_half`, `stream.lod_proxy_flora_quarter` | number | Ready half- or quarter-resolution section tree proxy meshes |
| `stream.lod_jobs_exact`, `stream.lod_jobs_half`, `stream.lod_jobs_quarter` | number | Queued, running, or completed mesh jobs awaiting retirement at each LOD |
| `stream.workers_configured` | number | Target surface chunk worker count |
| `stream.workers_started` | number | Successfully started surface chunk workers |
| `stream.workers_active` | number | Surface chunk workers currently processing jobs |
| `fluid.volume` | number | Fluid volume at the player |
| `fluid.inspect_volume` | number | Fluid volume at the latest `fluid inspect` target |
| `fluid.inspect_surface_y` | number | Fluid surface height at the latest `fluid inspect` target |
| `fluid.inspect_flow_x`, `fluid.inspect_flow_y`, `fluid.inspect_flow_z` | number | Flow velocity at the latest `fluid inspect` target |
| `fluid.loaded_volume` | number | Total finite fluid volume in loaded sections |
| `fluid.surface_y` | number | Fluid surface at the player |
| `fluid.queue_overflows` | number | Fluid solver queue overflow count |
| `weather.climate` | string | Local named climate regime, or `"unavailable"` outside a surface world |
| `atmosphere.valid`, `atmosphere.active` | bool | Column sample is valid / contains air at the player's height |
| `atmosphere.layer` | string | `Vacuum`, `Troposphere`, `Stratosphere`, `Mesosphere`, `Thermosphere`, or `Exosphere` |
| `atmosphere.altitude_m` | number | Physical reference altitude in metres, after game-height conversion |
| `atmosphere.temperature_k` | number | Local kinetic temperature in kelvin; zero in vacuum |
| `atmosphere.pressure_atm` | number | Local pressure in atmospheres |
| `atmosphere.density_kg_m3`, `atmosphere.density_ratio` | number | Local mass density / density relative to this column's reference surface |
| `atmosphere.column_fraction` | number | Remaining pressure fraction above the observer (0-1) |
| `atmosphere.molar_mass_kg_mol` | number | Mean molar mass in kg/mol |
| `atmosphere.ozone`, `atmosphere.ionization` | number | Normalized absorbing-layer / upper-air ionization proxies |
| `weather.phenomenon` | string | Dominant current weather phenomenon |
| `weather.cloud_genus` | string | Dominant WMO cloud genus, or `None` |
| `weather.cloud_cover` | number | Aggregate cloud cover from 0 to 1 |
| `weather.cloud_flags` | number | Bit mask of all WMO cloud genera currently present |
| `weather.cloud_layers` | number | Target cloud layers selected by the weather system before visual transitions (0-3) |
| `weather.cloud_reference_y` | number | Fixed cloud datum: active surface sea level, or Y=12 on a dry/flat world; 0 outside a valid atmosphere |
| `weather.cloud_bottom_y` | number | World Y of the lowest selected cloud base (datum plus layer offset), or 0 when no layer is selected |
| `weather.cloud_forced_frames` | number | Remaining forced-cloud update frames |
| `weather.temperature`, `weather.temperature_k` | number | Local air temperature in kelvin |
| `radiation.active` | bool | Whether the fixed-step radiation column is valid for the player's active surface region |
| `radiation.temperature_k` | number | Integrated radiation-column surface temperature in kelvin, or `0` when inactive |
| `radiation.baseline_temperature_k` | number | Climate temperature used when the current radiation region was bound, or `0` when inactive |
| `radiation.net_flux_wm2` | number | Latest net radiative flux at the column surface in W/m^2, or `0` when inactive |
| `radiation.equilibrium_temperature_k` | number | Instantaneous radiative equilibrium temperature in kelvin, or `0` when inactive |
| `radiation.step_count` | number | Fixed radiation integration steps completed for the current region, or `0` when inactive |
| `radiation.region_x`, `radiation.region_z` | number | Canonical 128-block radiation region containing the player; both are `-1` outside an active surface |
| `hydrology.active` | bool | Whether the bounded 128-block hydrology region is active for the player's surface cell |
| `hydrology.region_x`, `hydrology.region_z` | number | Canonical 128-block hydrology region containing the player; both are `-1` outside an active surface |
| `hydrology.player_region_x`, `hydrology.player_region_z` | number | Region implied by the player's canonical position while the surface is active |
| `hydrology.step_count` | number | Fixed hydrology solver steps completed for the current region |
| `hydrology.weather_ready` | bool | Whether the latest full 32x32 precipitation input pass is complete |
| `hydrology.weather_uniform` | bool | Whether the current precipitation input came from a spatially uniform forced/manual weather override |
| `hydrology.weather_samples` | number | Weather cells sampled during the latest simulation step |
| `hydrology.weather_reused_cells` | number | Cells still using the previous precipitation input during the latest step |
| `hydrology.weather_pending` | number | Cells remaining in the current precipitation refresh pass |
| `hydrology.weather_cursor` | number | Next coarse-grid cell index in the precipitation refresh pass |
| `hydrology.weather_passes` | number | Completed precipitation refresh passes for the active region |
| `hydrology.terrain_samples` | number | Terrain cells refreshed during the latest simulation step |
| `hydrology.terrain_pending` | number | Terrain cells remaining after an edit-triggered refresh pass |
| `hydrology.inputs_main_cpu_ms` | number | Main-thread time spent binding and refreshing hydrology inputs in the latest simulation step |
| `hydrology.solver_main_cpu_ms` | number | Main-thread time spent advancing the hydrology solver in the latest simulation step |
| `hydrology.total_water_m3` | number | Total surface, soil, and groundwater volume in the active coarse grid |
| `hydrology.total_sediment_kg` | number | Total suspended sediment mass in the active coarse grid |
| `hydrology.surface_water`, `hydrology.surface_water_m` | number | Surface water depth at the player's coarse cell, in metres |
| `hydrology.soil_moisture` | number | Bounded soil moisture feedback fraction from 0 to 1 |
| `hydrology.groundwater`, `hydrology.groundwater_m` | number | Groundwater depth at the player's coarse cell, in metres |
| `hydrology.runoff`, `hydrology.runoff_m3_per_s` | number | Runoff discharge from the player's coarse cell, in cubic metres per second |
| `hydrology.evaporation`, `hydrology.evaporation_m_per_s` | number | Configured evaporation rate, in metres per second |
| `hydrology.sediment`, `hydrology.sediment_kg_m2` | number | Sediment load at the player's coarse cell, in kilograms per square metre |
| `weather.pressure`, `weather.pressure_atm` | number | Surface pressure in atmospheres |
| `weather.humidity`, `weather.relative_humidity` | number | Relative humidity from 0 to 1 |
| `weather.dew_point`, `weather.dew_point_k` | number | Dew point in kelvin |
| `weather.wet_bulb`, `weather.wet_bulb_k` | number | Wet-bulb temperature in kelvin |
| `weather.wind`, `weather.gust`, `weather.visibility` | number | Normalized wind, gust, and visibility values |
| `weather.rain`, `weather.snow`, `weather.sleet` | number | Normalized precipitation-phase intensities |
| `weather.freezing_rain`, `weather.hail` | number | Normalized freezing-rain and hail intensities |
| `weather.lightning`, `weather.fog`, `weather.dust` | number | Normalized phenomenon intensities |
| `weather.rainbow`, `weather.aurora` | number | Normalized optical-phenomenon intensities |
| `weather.surface_count` | number | Tracked weather-affected surface count |
| `weather.active_fires` | number | Active weather fire count |
| `weather.fire_phase` | string | Nearest loaded fire phase: `inactive`, `igniting`, `flaming`, or `smoldering` |
| `weather.fire_position` | vec3 | Nearest loaded fire block position, or `[0,0,0]` when none is active |
| `weather.fire_distance` | number | Distance to the nearest loaded fire, or `-1` when none is active |
| `weather.fire_intensity` | number | Nearest fire combustion intensity from 0 to 1 |
| `weather.fire_fuel` | number | Nearest fire remaining modeled fuel load |
| `weather.fire_moisture` | number | Nearest fire fuel moisture from 0 to 1 |
| `weather.fire_local_heat` | number | Sheltered/submerged player heat exposure from all loaded fires |
| `weather.fire_local_smoke` | number | Sheltered/submerged player smoke exposure from all loaded fires |
| `weather.fire_ignitions` | number | Cumulative accepted ignitions, including spread |
| `weather.fire_spread_ignitions` | number | Cumulative ignitions caused by fire spread |
| `weather.fire_extinctions` | number | Cumulative fires that reached extinction |
| `weather.fire_suppressions` | number | Cumulative fire records reached by suppression |
| `weather.fire_burned_blocks` | number | Cumulative blocks consumed by fire, excluding other weather damage |
| `weather.fire_burn_sites` | number | Active persistent burn-recovery records |
| `weather.fire_recovered_sites` | number | Cumulative burn records that fully recovered |
| `weather.fire_dropped_ignitions` | number | Ignitions rejected at the bounded active-fire limit |
| `weather.fire_dropped_burn_sites` | number | Burn records dropped at the bounded recovery-record limit |
| `weather.tornado_active` | bool | Whether a local tornado is active |
| `weather.tornado_forced` | bool | Whether the active tornado came from debug forcing |
| `weather.tornado_phase` | string | `inactive`, `forming`, `intensifying`, `mature`, or `dissipating` |
| `weather.tornado_center` | vec3 | Current moving funnel-base position |
| `weather.tornado_distance` | number | Horizontal player distance, or `-1` when inactive |
| `weather.tornado_intensity` | number | Current lifecycle-scaled intensity from 0 to 1 |
| `weather.tornado_radius` | number | Core vortex radius in world units |
| `weather.tornado_funnel_height` | number | Condensation-funnel height in world units |
| `weather.tornado_wind_mps` | number | Maximum modeled tangential wind in meters per second |
| `weather.tornado_forced_frames` | number | Remaining forced-tornado update frames |
| `weather.tornado_blocks_damaged` | number | Cumulative tornado block removals this session |
| `weather.tornado_debris_emitted` | number | Cumulative block-debris particles emitted this session |
| `weather.tornado_dropped_effects` | number | Tornado effects dropped at the bounded effect-queue limit |
| `weather.forced_frames` | number | Remaining forced-weather update frames |
| `weather.damage_enabled` | bool | Environmental weather effects are enabled |
| `target.subvoxel` | bool | The nearest solid hit belongs to the Homeworld gallery or a natural tree’s wood |
| `target.owner` | number | Natural wood uses a hash of the root address. Gallery birch 1, oak 2, rock 3, wall 4. Platform, ordinary hit or miss 0 |
| `target.fine` | vec3 | Integer fine cell in eighths of a block, relative to the tree root or gallery. Check `target.subvoxel` first |
| `target.distance` | number | Physical blocks from the interaction eye to the nearest solid hit, zero on miss |
| `target.hit` | bool | Current solid raycast hit exists |
| `target.position` | vec3 | Current raycast block position; only meaningful when `target.hit` is true |
| `target.address.face`, `target.address.u`, `target.address.v`, `target.address.radial` | number | Authoritative cube cell address for the current solid hit; values are `-1` without an address |
| `target.block` | string | Target block name, or `air` when there is no hit |
| `render.debug_mode` | string | Active world-surface render debug mode, `final` by default |
| `render.cloud_layers` | number | Cloud layers in the last prepared local spherical cloud field, including fading layers (0-6). Zero without a local spherical cloud field. |
| `render.monitor_refresh_hz` | number | Current monitor refresh rate reported by the window backend |
| `render.window_isolated` | bool | Hidden native window with no focus, normal cursor mode and no active audio device |
| `render.vsync` | bool | Whether the window backend accepted the VSync window flag |
| `block.catalog_count` | number | All ordinary/natural and color block identities |
| `block.natural_count` | number | Natural block identities across both ranges, including Stage 06 flora and the [landscape additions](visual/homeworld-wildflowers.dsl) |
| `block.stage05_count` | number | Geological, soil, biogenic, and fire-residue identities added in Stage 05 |
| `block.gallery_active` | bool | Whether a Stage 05 gallery was successfully placed in this process |
| `block.gallery_origin` | vec3 | Origin of the latest successful block gallery |
| `cell.known` | bool | Whether the latest `cell inspect` target has a resolved cell |
| `cell.block` | string | Block name at the latest inspected cell |
| `cell.water_volume` | number | Authoritative water volume, 0–255, at the latest inspected cell |
| `cell.submerged` | bool | Whether that cell has positive water volume |
| `cell.flood_tolerance` | number | Plant flood tolerance class: 0 intolerant, 1 tolerant, 2 aquatic, -1 non-plant/unknown |
| `block.gallery_placed` | number | Blocks placed by the latest successful gallery command |
| `block.gallery_rows` | number | Deterministic family rows in the gallery |
| `flora.catalog_count` | number | Real-world Homeworld taxa in the Stage 06 catalog |
| `flora.sample_tree` | string | Deterministic tree taxon at the latest `flora sample`, or `none` |
| `flora.sample_ground` | string | Deterministic understory taxon at the latest sample, or `none` |
| `flora.sample_burn_stage` | string | Fire-recovery succession stage at the latest sample |
| `flora.sample_biome` | string | Homeworld biome at the latest sample |
| `flora.sample_substrate` | string | Soil or surface substrate at the latest sample |
| `flora.sample_habitat` | vec3 | Temperature in K, moisture, and usable light at the latest sample |
| `flora.sample_temperature` | number | Temperature in K at the latest sample |
| `flora.sample_moisture` | number | Moisture fraction at the latest sample |
| `flora.flood_affected` | number | Loaded flora structures with active flood exposure in the latest simulation step |
| `flora.flood_damaged` | number | Loaded flora structures currently carrying flood damage |
| `flora.flood_dead` | number | Flora structures removed by flood mortality in the latest simulation step |
| `flora.gallery_active` | bool | Whether a Stage 06 flora gallery was successfully placed |
| `flora.gallery_origin` | vec3 | Origin of the latest successful flora gallery |
| `flora.gallery_placed` | number | Blocks placed by the latest flora gallery command |
| `flora.gallery_trees` | number | Tree specimens in the latest flora gallery |
| `flora.gallery_ground` | number | Ground-plant specimens in the latest flora gallery |
| `flora.near_active` | bool | Whether `flora near` has completed in this process |
| `flora.near_count` | number | Unique loaded flora roots within the latest `flora near` radius |
| `flora.near_nearest_kind` | string | Structure kind of the nearest flora root, or `none` when the result is empty |
| `flora.near_nearest_taxon` | string | Taxon common name of the nearest flora root, or `none` |
| `flora.near_nearest_root` | vec3 | Nearest root in world or cube-local map coordinates. For native trees Y is the ground, one block below the first log |
| `flora.near_nearest_bounds_min` | vec3 | Minimum legacy world-space or cube-local bounds of the nearest structure |
| `flora.near_nearest_bounds_max` | vec3 | Maximum legacy world-space or cube-local bounds of the nearest structure |
| `flora.near_nearest_distance` | number | Horizontal distance from the player to the nearest structure bounds, or -1 when none |
| `flora.near_nearest_primary` | string | Primary block of the nearest structure |
| `flora.near_nearest_accent` | string | Accent block of the nearest structure |
| `flora.near_nearest_wind_response` | number | Wind response of the nearest structure |
| `ship.docked`, `ship.dock_distance` | bool, number | A parked hull on the active Homeworld and its distance in metres, or -1 when absent |
| `ship.driving` | bool | Player is driving a ship |
| `ship.mode` | string | Current ship drive mode |
| `ship.loadout`, `ship.mass_kg` | string, number | Homeworld drive configuration and total mass. `explorer` weighs 12000 kg and `laden` weighs 48000 kg. |
| `ship.speed`, `ship.target_speed` | number | Relative speed and forward cruise setting after the altitude limit, in m/s on spherical Homeworld |
| `ship.braking_distance`, `ship.travelled` | number | Predicted stop distance and actual surface flight path in metres |
| `ship.autopilot.active`, `ship.autopilot.phase` | bool, string | Automatic flight to the selected pin is engaged. Phase is `off`, `align`, `climb`, `cruise` or `brake`. |
| `ship.autopilot.altitude` | number | Planned minimum altitude in metres above the reference sphere, zero when off. |
| `ship.land.active`, `ship.land.phase` | bool, string | Vertical landing assist and its phase, `off`, `descend` or `flare`. The drive mode is `LANDING` while active. |
| `ship.nav.active`, `ship.nav.bearing_valid` | bool | A marker is selected on the piloted Homeworld surface, and its direction is defined, respectively |
| `ship.nav.turn`, `ship.nav.distance` | number | Signed degrees to turn from the nose (right positive) and great-circle range in reference-sphere metres |
| `ship.nav.closing`, `ship.nav.eta` | number | Ground range reduction in m/s and estimated seconds at the current rate. ETA is zero below 0.5 m/s or without a bearing. |
| `ship.nav.overhead`, `ship.nav.brake` | bool | Within 5 m of the marker on the map, and within projected braking distance plus half a second of travel, respectively |
| `ship.approach.active` | bool | Piloting a ship on spherical Homeworld |
| `ship.approach.below`, `ship.approach.path` | string | Swept hull scan down and along current velocity. `solid` means contact, `clear` means clear within range, `pending` means terrain unresolved, `off` means no scan. |
| `ship.approach.clearance` | number | Free drop in metres within 64 m, including the flight solver's contact margin. Returns -1 without a solid below. |
| `ship.approach.descent`, `ship.approach.drift` | number | Downward speed (negative when climbing) and horizontal speed in m/s |
| `ship.approach.range` | number | Current path scan length in metres, zero at rest |
| `ship.approach.distance`, `ship.approach.seconds` | number | Free travel and time to contact at current velocity, both -1 without a solid on the path |
| `ship.approach.brake` | bool | A solid on the path lies within the stopping distance plus half a second of travel |
| `ship.approach.landing` | string | `ready` for a supported landing and clear passenger exit, `slow` if above 0.5 m/s, `blocked` for an unsuitable site, `off` outside docking range or without a measured surface |
| `ship.approach.pad` | string | Vertical landing site under the ship. `ready` means dry, continuous support and room to disembark. Other results are `wet`, `blocked`, `pending` and `off` when there is no vertical approach to a known surface. |
| `ship.braking`, `ship.contact`, `ship.waiting` | bool | Active brake, hull stopped against a solid, or waiting for terrain. A successful move clears contact and waiting. |
| `ship.contacts`, `ship.waits` | number | Separate solid stops and terrain waits since boarding, including events between screenshots |
| `ship.fuel`, `ship.input_frames` | number | Fuel remaining and outstanding 60 Hz input frames |
| `render.pick.active` | bool | Whether `render pick` has completed in this process |
| `render.pick.hit` | bool | Whether the latest screen-space pick hit a block |
| `render.pick.screen` | vec3 | Screen X/Y used by the latest pick; Z is zero |
| `render.pick.ray_origin` | vec3 | Camera ray origin in render-world coordinates |
| `render.pick.ray_direction` | vec3 | Normalized camera ray direction |
| `render.pick.position` | vec3 | Integer block position hit by the latest pick |
| `render.pick.normal` | vec3 | Hit-cell normal reported by the raycast |
| `render.pick.address.face`, `render.pick.address.u`, `render.pick.address.v`, `render.pick.address.radial` | number | Authoritative cube cell address for the latest pick; values are `-1` without an address |
| `render.pick.distance` | number | Physical ray distance to the first hit surface in metres, or -1 on a miss |
| `render.pick.block` | string | Block name at the pick position, or `Air` |
| `render.pick.liquid` | bool | Whether the picked block is liquid |
| `render.pick.flora` | bool | Whether the picked block belongs to a generated flora structure |
| `render.pick.flora_kind` | string | Flora structure kind at the pick, or `none` |
| `render.pick.flora_taxon` | string | Flora taxon common name at the pick, or `none` |

| `render.pick.flora_root` | vec3 | Root position of the picked flora structure. Cube-native trees report `(u, groundY, v)` on `render.pick.address.face` |
| `render.water_debug` | bool | Water section bounds are enabled |
| `render.water_debug_through` | bool | Water bounds draw through terrain |
| `render.water_triangles` | number | Water debug pass triangle count |
| `render.coverage.frame_sequence` | number | Monotonic render-frame sequence for the committed coverage snapshot |
| `render.coverage.observation_sequence` | number | Coverage observation consumed by that render frame |
| `render.coverage.requested`, `render.coverage.admitted` | number | Requested and admitted cube columns in that observation |
| `render.coverage.saturated` | bool | Whether the consumed coverage observation was saturated |
| `render.coverage.target_exact`, `render.coverage.target_half`, `render.coverage.target_quarter` | number | Target-LOD histogram copied at render-frame start |
| `render.coverage.active_exact`, `render.coverage.active_half`, `render.coverage.active_quarter` | number | Active-LOD histogram copied at render-frame start |
| `render.coverage.target_missing_sections` | number | Loaded materialized sections missing target-LOD readiness at render-frame start |
| `render.coverage.live_pending` | number | Requested exact columns waiting for terrain, neighbors, meshing, upload or a matching remote tile. Their footprints remain eligible for remote terrain. |
| `render.coverage.live_requested` | number | Exact columns including remote edit neighbors before frustum culling, zero outside this pass |
| `render.coverage.live_local`, `render.coverage.live_backup` | number | Columns assigned to resident exact models and to same-source replacement models |
| `render.coverage.live_changes` | number | Columns present in consecutive frames whose source changed |
| `render.coverage.monument_draws` | number | Relic mesh submissions to the main pass this frame |
| `render.coverage.monument_parts` | number | Submitted structural boxes across all detail levels, including occluded parts |
| `render.coverage.monument_walk` | number | Subset of submitted parts for walkways, doors, lights and railings |
| `render.coverage.monument_shadows` | number | Relic meshes submitted during a shadow refresh. Cached shadow frames can report zero |
| `render.coverage.monument_missing` | number | Failures to build or upload a requested monument layer this frame |
| `render.coverage.live_missing`, `render.coverage.live_duplicates` | number | Failed snapshots or uploads and repeated source keys. Either discards the whole candidate list |
| `render.coverage.far_range`, `render.coverage.far_quality` | number | Requested remote coverage in chunks and detail preset |
| `render.coverage.landscape_shadows` | number | Terrain models submitted for the wide shadow map, including offscreen casters. Zero on cached frames |
| `render.coverage.landscape_pending` | number | 1 when the renderer deferred a wide shadow refresh and reused an older map this frame. 0 after refresh, on a current map, or when the pass is disabled or unavailable |
| `render.coverage.landscape_monuments` | number | Monument models submitted for the wide shadow map, separate from near `monument_shadows` |
| `render.coverage.landscape_triangles` | number | Total terrain and monument triangles submitted during a wide shadow refresh |
| `render.coverage.far_patches` | number | Selected fixed tiles outside exact columns, including offscreen tiles |
| `render.coverage.far_built` | number | Remote tiles uploaded or rebuilt this frame |
| `render.coverage.far_upload_limit`, `render.coverage.far_upload_budget_us` | number | Maximum remote tiles per frame and soft publication time budget in microseconds |
| `render.coverage.far_upload_bytes` | number | Terrain and water vertex bytes successfully published this frame |
| `render.coverage.far_tickets` | number | Outstanding worker tickets, including completed jobs waiting for upload |
| `render.coverage.far_resident` | number | Allocated remote tiles, including standby tiles under live columns and both sets during replacement |
| `render.coverage.far_published` | number | Tiles in the last complete terrain cover, including standby and offscreen tiles. Zero until a complete set can be drawn. |
| `render.coverage.far_cpu_tile_bytes` | number | Resident tile structures with inline samples and any retained CPU vertex arrays. Excludes tree nodes, worker buffers and raylib metadata allocations |
| `render.coverage.far_gpu_vertex_bytes` | number | Resident terrain and water vertex buffer payloads, including offscreen models. Excludes driver overhead, textures and other passes |
| `render.coverage.far_pending` | number | Remote tiles waiting for sampling, meshing or upload, including hidden replacements under exact columns. Wait for zero with `far_patches > 0` before comparing settled views. |
| `render.coverage.far_faces` | number | Bit mask of selected cube faces in +X, −X, +Y, −Y, +Z, −Z order, starting at bit 0 |
| `render.coverage.far_missing` | number | Remote allocation, sampling, upload or edit admission failures this frame |
| `render.coverage.far_draws`, `render.coverage.far_water` | number | Submitted remote terrain and water models |
| `render.coverage.far_edited` | number | Extra exact columns for edited terrain and adjacent edges, included in `live_requested` |
| `render.coverage.far_cached` | number | Selected tiles whose ground and cave samples came from the disk cache |
| `render.coverage.live_held` | number | Columns drawn from backup while a completed local upload is deliberately held |
| `render.coverage.main_admission_culled_columns` | number | Loaded cube columns rejected because they were outside the consumed admission set |
| `render.coverage.main_distance_culled_columns` | number | Admitted columns rejected by the main pass physical distance |
| `render.coverage.main_candidate_sections`, `render.coverage.main_frustum_culled_sections` | number | Main-pass sections entering frustum testing and those culled by it |
| `render.coverage.main_visible_sections` | number | Main-pass sections passing physical distance, admission and frustum checks |
| `render.coverage.main_target_lod_missing_sections` | number | Visible main-pass sections not ready at their target LOD |
| `render.coverage.main_drawn_sections` | number | Visible main-pass sections that submitted at least one model |
| `render.coverage.main_solid_draws`, `render.coverage.main_water_draws`, `render.coverage.main_flora_draws` | number | Main-pass solid, water and flora model submissions |
| `render.coverage.main_solid_triangles`, `render.coverage.main_water_triangles`, `render.coverage.main_flora_triangles` | number | Triangles submitted by each main-pass model class |
| `render.coverage.shadow_admission_culled_columns`, `render.coverage.shadow_distance_culled_columns` | number | Shadow-pass columns rejected by admission and physical distance |
| `render.coverage.shadow_candidate_sections`, `render.coverage.shadow_frustum_culled_sections` | number | Shadow-pass sections entering shadow visibility and those culled |
| `render.coverage.shadow_visible_sections` | number | Shadow-pass sections passing admission, distance and shadow visibility |
| `render.coverage.shadow_target_lod_missing_sections` | number | Visible shadow-pass sections not ready at their target LOD |
| `render.coverage.shadow_drawn_sections` | number | Visible shadow-pass sections that submitted at least one model |
| `render.coverage.shadow_solid_draws`, `render.coverage.shadow_water_draws`, `render.coverage.shadow_flora_draws` | number | Shadow-pass solid, water and flora submissions; water is currently always zero |
| `render.coverage.shadow_solid_triangles`, `render.coverage.shadow_water_triangles`, `render.coverage.shadow_flora_triangles` | number | Triangles submitted by each shadow-pass model class |
| `settings.autosave` | bool | Autosave state (false in debug mode) |

`target.*` follows the interaction rig's forward direction; assigning a different entity rig to the render slot does not redirect player selection.

The [Pine Bay revisit](visual/pine-bay-revisit.dsl) compares `render.coverage.*` after two arrivals. A cube focus jump wider than the one-column hysteresis band starts a fresh LOD selection. Continuous movement retains the previous target within the band, including across the longitude wrap.

### Note on the `stream.cube.*` rows above

Those fields report the **last successful** coverage observation and keep the
last values when a later call is rejected. `observation_sequence` identifies that
observation. `ready` is terrain readiness; `target_lod_ready` and
`target_lod_missing_sections` describe section readiness at the target LOD;
`visual_ready` is the conservative local combination of terrain and target-LOD
readiness, not proof of full-viewport drawing. `stream.surface_ready`
is also local terrain readiness and is never a visual or full-coverage
certificate. `duplicates` and `stale` describe the latest planning pass: a
duplicate is an admitted request already satisfied by a current-generation
resident, while stale residents are evicted before replacement. When
`stream.cube.saturated` is true, a route must not assert
`requested == admitted == ready`. See the
[activation contract](cube-contract.md).

`render.coverage.*` is committed only after the main world draw pass. Its
`observation_sequence` is the coverage result consumed by that frame; it can lag
the latest scheduler observation, but it must match on a completed frame before
comparing admitted/drawn evidence. Admission or visibility counters never imply
that all admitted columns were drawn.


## Command catalog

These are the commonly used command forms. Commands are dispatched through the
same debug control implementation used by the test harness, so a command can
also be rejected by the current game state (for example, `teleport` before
`start`). A rejected or failed command aborts the current DSL block.

Base chunk diagnostic fields are captured once per DSL observation point and
reused by its assertions. They never scan LOD sections; their
`stream.chunks.lod_consistency` is `not_captured`. The first `stream.lod_*`
query takes a separate detailed snapshot, reused by subsequent LOD queries.
It does not replace the base snapshot. `stream.lod_capture_id`,
`stream.lod_frame_id`, `stream.lod_simulation_tick`, and
`stream.lod_world_generation` identify that detailed observation, independently
of the corresponding `stream.chunks.*` fields. Both groups refresh after a
frame advance, world-context change, or successful debug command (also after
a dispatched command reports failure). Unrelated fields do not capture LOD.

`make test-chunk-diagnostics-e2e` exercises these contracts in a real Hyprland
game process: stable repeated reads, independent lazy LOD capture, command
and frame invalidation, and Homeworld/planet transitions. It uses an isolated
temporary save/settings directory and preserves its DSL and log on failure.
The same route loads a test plugin against both stream service versions and
checks screenshot/report capture identity. It requires `uv` for report checks.

`blocked_reason` summarizes current queued work, independently of history.
Completed meshes and generation results take precedence because the main
thread can drain them, followed by unavailable workers, full queues, and
pending generation/mesh work. `none` does not certify local terrain readiness;
use `stream wait` or `stream.surface_ready` for that. `last_event_*` retains
budget deferrals and failures even after queues drain. Its time is a monotonic
wall-clock timestamp, and locations use chunk/section indices, not blocks.

`stream profile` starts an uncapped stationary measurement at the current scene camera. The first 120 frames warm up the scene. The following 600 frames feed `scene-perf.keyvalue` in the run directory. Use `wait until perf.report_written` before reading the report. A value of -1 for `first_settled_frame` means the queues and workers never stayed idle for 30 consecutive frames in the window. Run each sample in a fresh process for an independent peak RSS.

`stream profile` also accepts an active space flight. In space, use the frame
timings and space draw counts. Surface queues, surface render distance and
settling counters describe the surface pipeline only. `stream wait` and
`stream audit` still require an active surface.

Sampling clears the window's VSync hint and frame-rate cap; both are restored as soon as the report is written, so a scene must wait for `perf.report_written` before asserting `render.vsync`. While a sample is running, `stream audit` and `stream wait` are rejected with `stream_operation_in_progress` instead of starting. A second `stream profile` also fails — either because the sample is still running or because a report was already written — and replies:

```text
DEBUG_CONTROL stream profile ok report=scene-perf.keyvalue
DEBUG_CONTROL stream profile error reason=stream_profile_unavailable
```

A successful start is followed by the usual `DEBUG_SCRIPT complete`; the error reply also fails the current block with `DEBUG_SCRIPT error ... code=callback`.

The report selects frames whose draw wall time reaches or exceeds that run's unrounded nearest-rank `cpu_draw_p95_ms`, including ties. Compare `slow_draw_complete_frames` to `slow_draw_frames` before using the breakdown. The complete frames contribute to `slow_draw_wall_mean_ms` and to each stage's `slow_draw_<stage>_wall_mean_ms` and `slow_draw_<stage>_main_cpu_mean_ms`. The eight wall means add up to the draw mean within report rounding. Main CPU measures time scheduled on the game thread. GPU queries have a separate sample window around the world pass.

A selected frame whose stage markers are missing or out of order is dropped rather than averaged into the breakdown. `slow_draw_dropped_frames` counts those drops and splits into `slow_draw_dropped_missing_start` (no draw start marker) and `slow_draw_dropped_incomplete_stage` (a stage interval was missing or negative), so `slow_draw_frames - slow_draw_complete_frames == slow_draw_dropped_frames`. A run with no slow frames and a run whose instrumentation broke both print `complete=0`; the drop counters are what separates them.

The queue and synchronous-rebuild budgets are window-shaped like the `sample_*` fields: `sync_rebuild_target` compares `sample_sync_rebuilds`, and `queue_capacity_target` fails only on a sustained queue-full state (`sample_queue_full_longest_streak_frames` reaching the stability window), never on a single refused submission and never on a momentary saturation that refused nothing. The lifetime `sync_rebuilds` and the queue peaks remain in the report as context.

| Stage | Interval ends after |
|---|---|
| `background` | Plugin update, begin drawing and background, starting at the existing update marker |
| `world_prepare` | GPU query setup and world frame preparation |
| `shadow` | Shadow pass |
| `world_main` | Entering 3D mode and drawing the main world |
| `scene_and_ui` | Remaining 3D actors and effects, overlays, HUD and plugin drawing |
| `end_drawing` | raylib flush, swap and event handling in `EndDrawing()` |
| `capture_and_audit` | Screenshot, debug trace and stream audit hooks |
| `resource_stats` | Streaming statistics and render-resource snapshots, ending at the existing frame boundary |

### Surveying a distant site

On foot or floating on Homeworld, press `T` (`ui key t`) for a 4x scope.
Radio signals can cross trees, local hills and fog. The planet itself blocks
signals below the horizon. Follow the amber pointer to the deck or the opening
of a ring. A cyan `RADIO LOCK` identifies the signal even when the structure
is hidden. Press `H` (`ui key h`) to mark the site and select it for navigation.
An early press leaves the pin alone and the aiming prompt updates as you turn.
Repeated marks reuse the existing pin and preserve its name and color.
`T` closes the scope and `M` opens the map.
The [survey replay](visual/planet-signals.dsl) compares the scope and flight
ranges and checks that marking off target leaves the pin alone.
`F2` opens photography at the current magnification. Leaving photography
returns to the unaided view. The [navigation replay](visual/planet-navigation.dsl)
checks these transitions, marker editing, field log scrolling and cruise at
`--resolution 640x480`. While the field log is open the wheel selects entries
and the map scale stays fixed.

The [discovery replay](visual/planet-discovery.dsl) starts on foot in the
spawn clearing. The player records the clearing with `J`, `N` and `Enter`,
walks toward the signal and uses `T` and `H` to mark the ring. After deploying
and boarding the starter ship, `G` flies to the selected site. The field log
then supplies the return waypoint. The pilot moves from the waypoint to the
nearby takeoff spot, descends within 64 m and presses `U` to land and `E` to
leave the ship. The last few metres back to the starting point are on foot.
Run `python3 tests/test_planet_discovery_e2e.py` or pass a 1280×720 run
directory to check the scope, both log selections, spherical distances and
landing against 21 pairs of images and reports. The route uses the initial
fuel supply and keeps the HUD visible.

For a shorter check, run `python3 tests/test_planet_discovery_e2e.py --scope`.
It stops at the first `marker list` after six captures. Pass `--scope RUN_DIR`
to check a saved short run. The two scope views check that the aiming prompt
changes to a radio lock without leaving a warning above the reticle.

### Session, rendering, and world

```text
start
terrain flat|varied
terrain history on|off
world seed SEED
world seed auto
status
pause on|off
hud debug on|off
hud visible on|off
world topology
screenshot
save
load
map
map zoom LEVEL
map layer liquids on|off
surface debug home
surface pose LONGITUDE LATITUDE RADIAL YAW PITCH
surface address FACE U V ALTITUDE YAW PITCH
surface monuments
surface monument KIND INDEX X Y Z LOOK_X LOOK_Y LOOK_Z
surface debug planet temperate|desert|ice|lava|crater SEED
water debug
water debug on|off
water debug through
water debug through on|off
view first|third
photo on|off|reset
photo move RIGHT UP FORWARD
photo look YAW PITCH
photo fov DEGREES
photo speed METRES_PER_SECOND
photo light MULTIPLIER
photo fog OPTICAL_DEPTH_PER_KM
photo exposure EV
photo neutral
view distance CHUNKS
render pick SCREEN_X SCREEN_Y
render lod delay FRAMES
render far CHUNKS DETAIL
render subvoxel on|off
render subvoxel carve X0 Y0 Z0 X1 Y1 Z1
render rock PATH VIEW X Y Z SIZE COUNT
render rock off
render shader export|reload|builtin
render debug final|off|albedo|normal|ao|diffuse|specular|shadow|clay
render debug lod-reference|lod-depth|lod-material|lod-root|lod-owner
render debug lod-2|lod-4|lod-8|lod-adaptive|lod-level
render debug lod-adaptive-depth|lod-adaptive-material|lod-adaptive-root|lod-adaptive-owner
world time PHASE
world time auto
```

`world time PHASE` pins the Homeworld day phase for visual previews; `PHASE`
is a fraction of a day in `[0,1]` (0.5 is local noon, 0.25 is sunrise).
`world time auto` removes the override and resumes the simulated clock.
The screenshot report still records the effective `world.day_time`.
`view distance CHUNKS` sets the local render distance for this session
(integer 1–12). At altitude the effective distance can increase by up to
two chunks, capped at 12. On Varied Homeworld, the renderer selects fixed
tiles on six cube faces beyond the 12-chunk rolling window. Edited columns
and their four neighbors can extend the exact window. Terrain samples use
an optional disposable file `voxelcraft-far.bin` in `$XDG_CACHE_HOME` or
`$HOME/.cache`. Set `XDG_CACHE_HOME` to an empty temporary directory before
starting the game to reproduce a cold start. The file contains no player edits.
Run `python3 tests/test_far_lod_e2e.py` for a warm restart, a seed change,
cache truncation and a bridge visible from beyond the rolling window.
The [river replay](visual/pine-bay-river.dsl)
checks a wet river cell and records four views of the outlet.

Run `python3 tests/test_distant_terrain_e2e.py` to replay the
[Pine Bay skyline](visual/pine-bay-distance.dsl) at both distance settings,
including a lateral flight and a view from a cube face boundary.
For distant terrain screenshots, use
`wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800`
after moving the camera or changing detail. Check `render.coverage.far_missing`
separately for failed requests. A partially loaded frame can have zero uploads
while workers sample terrain. `stream wait` settles only the nearby surface.
`render pick SCREEN_X SCREEN_Y` casts the current camera ray through one screen
pixel and reports the hit cell, block identity, normal, physical hit distance and
the exact ray used. When the picked block is owned by a generated tree or alien
flora structure, the reply also names its structure kind, taxon and root. It is
a read-only probe for connecting a visible artifact to world data; a miss is
reported as `hit=0`. The pick range is the current render maximum plus two
chunks so geometry outside the active draw range is still distinguishable from
a screen-space-only artifact. This is a world-cell raycast, not a framebuffer
depth read: if a visible mesh reports a miss, its rendered geometry is not backed
by a readable cell on that camera ray.
`render far CHUNKS DETAIL` sets the remote coverage target (16–32768 chunks,
2048 by default) and detail preset (1–3, default 2) for Homeworld `varied`
in the `final` pass. Higher detail retains smaller tiles farther away. The
range is measured in 16-block units of chord distance and includes tiles
intersecting its boundary. At 2048 and above the engine also covers the
distance to the geometric horizon at the current altitude. A value of 32768
selects all six faces for stress tests. The planet occludes hidden tiles
during drawing. This process-local command leaves `view distance` unchanged.
Replay [the remote terrain scene](visual/pine-bay-lod-far.dsl) to inspect
coverage, a saved edit and a three-face corner.

[Replay the remote budget scene](visual/planet-far-budget.dsl) to compare
three detail presets at the same position and range. Detail 1 publishes up to
64 tiles in 2 ms per frame, detail 2 up to 96 in 3 ms, and detail 3 up to 128
in 4 ms. The renderer checks time between publications and always allows the
first ready tile to make progress. The time budget covers polling and upload.
It does not bound total frame time. These presets belong to `render far`
independently of the graphics menu. Each screenshot report records the
budget, resident bytes and `far_cached` sample provenance together. Compare
settled views with zero tickets and zero pending tiles. A retained tile can
keep its cache provenance across a preset change.

The [first terrain replay](visual/planet-first-cover.dsl) captures a new world,
a jump above the coast, and a reload. Homeworld displays the terrain progress
bar while the first set is incomplete. At the default range it first builds
a coarser set from the same ground, cave and ocean samples, keeping the
ground beneath the camera detailed. It then refines in the background.
While the bar is visible, the simulation pauses and walking and ship input
windows keep their remaining frames. Pilot controls, including exit, and
world interactions resume after the first complete view. Menus stay usable.
Hiding the HUD, choosing a diagnostic render mode or enabling water debug
removes the bar and its pause. Photo mode keeps its own pause.
`render.coverage.far_published > 0` indicates a complete set is available
even while `far_pending` is positive. A jump beyond the previous coverage
or a new world can clear that set. Crossing a cube edge keeps it.
`stream.surface_ready` only tests local terrain around the player.
`far_missing` counts failures in this frame and can be zero during startup.
Run `python3 tests/test_planet_first_cover_e2e.py` to use an empty cache,
check the sea and shelf faces in the captures and match them against each
published frame. Pass a run directory recorded with `--trace-frames` to
check existing captures.

`render lod delay FRAMES` exercises the normal Homeworld `final` pass. A value
from 1 through 36000 requests a rebuild on one ready exact column beyond 30
blocks and holds one completed section for that many upload passes. Other
uploads proceed. Zero cancels the hold. Use `wait until render.coverage.live_held == 1 timeout 300`
to capture the delayed frame and wait for zero to check release. The
[flight replay](visual/pine-bay-lod-live.dsl) exercises both transitions.
The window covers up to 12 chunks on varied Homeworld terrain. At cruise speed the upper limit falls to four chunks. The horizon follows the direction of travel by up to 64 m. Published tiles retain their old borders until the entire next set can take over. Between 320 and 1280 metres above the surface the radius shrinks to zero. Edited cells and their edges keep exact coverage. Local
view distance controls which resident columns may take over. Wait for both `live_pending` and `far_pending` to reach zero before comparing views.
Fully published windows have `live_local + live_backup == live_requested > 0`. These are
ownership counts before visibility tests. They do not measure pixel coverage.

`render shader export` writes the expanded built-in GLSL to `world.frag`
and `water.frag` in the game's working directory. Use an isolated directory
and trusted edits only. Export never overwrites a file. While playing,
including in photo mode, `render shader reload` reads both regular files
(1 byte through 256 KiB each, no symlinks or NUL bytes). Keep the exact
`#version 330` first line with an LF ending, active uniform names and
types, vertex inputs and `finalColor` output. The renderer compiles the
surface, `MONUMENT` variant and water before switching all three together.
A read, compile, link or binding error keeps the last working set. Driver
hangs and faulty shader logic cannot be detected this way. `render shader
builtin` restores the original programs without recreating the world,
textures or geometry. Commands accept no paths or source text.

Replies carry `action`, `active=builtin|preview` and `revision`. Only a
successful reload increments `revision`. Reinitializing the renderer
(for example on a quality change) resets these to `builtin` and `0`.
On failure the reply adds `reason` and the script block fails. Send shader
commands as separate `--debug-stdin` blocks to retry in the same process.

`render debug MODE` selects a world-surface diagnostic view for subsequent
frames. `final` restores the normal exposure/fog pipeline and `off` is its alias.
`albedo` shows texture times vertex color, `normal` shows geometric normal
remapped to RGB, `ao` shows the scalar ambient-occlusion input, `diffuse` and
`specular` show their final RGB lighting contributions, and `shadow` shows the
shadow-visibility factor as grayscale. These inspection modes bypass exposure, tone
mapping, fog and underwater absorption while preserving textured alpha cutouts.
The mode is process-local and persists across quality changes and world
transitions until changed; it is not saved in settings. In the modes above, water, clouds, sky, planets and entities keep their normal appearance. `shadow` keeps the same distant tiles and depth range as
`final` above water on varied Homeworld. It displays the stronger of the local
and landscape shadows. Wait for `render.coverage.landscape_shadows > 0` and
`render.coverage.landscape_monuments > 0` in the same expression after
changing the sun angle to observe both submissions during one refresh.
For fixed-camera comparisons, first let the new camera render. Then wait for
`render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.landscape_pending == 0`
in the same frame. The last tile can arrive before its shadow is redrawn.
This waits for deferred work and does not require an enabled shadow pass.

`clay` checks geometry in the live scene. Its distant tiles, depth range,
alpha cutouts and shadows follow `final`. Terrain, monuments and water use
neutral shading from geometric normals with a distance cue. Clouds, sky
objects, actors, the pilot's hull, particles and post-processing are omitted.
Use `hud visible off` for clean captures. The [paired views](visual/planet-clay.dsl)
wait for `render.coverage.target_missing_sections == 0` as well as live and
far readiness before comparing the two views. `render debug final` restores
normal shading. This inspection mode has a different rendering workload and
cannot serve as a performance baseline for `final`.

The [aliasing replay](visual/planet-moire.dsl) takes one still and three
small camera steps at each of three sites. Run it at 1280×720 and 2560×1440
with the same settings. Use the two run directories as `LOW` and `HIGH` in
`python3 tests/test_planet_moire_e2e.py LOW HIGH --blur-control --out build/moire-review`.
The checker needs Pillow and NumPy. Add a third run directory after `HIGH`
to compare a 1280×720 candidate against the same reference. If a change
alters shape or colour, render a matching high resolution reference for it.

The checker rejects incomplete coverage and mismatched cameras or simulation
ticks. It downsamples the larger images and reports brightness errors and
changes in those errors between views. Review the crops and `edge_gain`
alongside the blurred control to spot lost detail. These measurements have
no automatic pass threshold. Use `--self-test` alone to test the metrics.

The [cave lake replay](visual/planet-water-coverage.dsl) captures four
moving views at 1280×720. Use `python3 tests/test_planet_water_coverage_e2e.py RUN`
with Pillow to check the run directory. Two fixed crops must stay blue.
Within each crop, fewer than 3% of horizontal pixel pairs may differ by
eight or more grey levels. The limit for the same pixels in successive
views is 5%. These thresholds apply only to this camera path.

The [shelf cruise](visual/planet-horizon-flight.dsl) records eight consecutive
clay frames as the live radius shrinks and 24 more at 160 m/s. The start,
braking endpoint and settled view bring the total to 35.
Run `python3 tests/test_planet_horizon_flight_e2e.py RUN --csv coverage.csv`
to check an existing replay and export its moving frames. The checker
compares the actual render sequence, ownership totals and the visible shelf.
At cruise speed the horizon may temporarily cover all requested columns.
For this 1280×720 flight, the CSV retains `wide_fraction`, the fraction
of dark pixels centered in a dark 5×5 patch. A continuous rock face can
raise this number even at full detail. To measure steps on both slopes,
the checker compares each pixel against the majority of its 33×33
neighborhood, using gray levels below 135 for dark rock. It counts dark
risers against a bright slope and bright treads against a dark slope.
The fraction centered in a 5×5 patch of the same kind must have a median
below 4% for each kind over the 24 cruise frames. Every frame must show
both kinds, with over 15,000 step pixels and over 15,000 dark pixels.

For a different HUD-free clay burst, add `--burst FIRST COUNT`, with FIRST
counted from zero, `--sky X Y` for an unobstructed background sample and
`--ground LEFT TOP RIGHT BOTTOM` for a rectangle that must stay occluded.
Coordinates use pixels and exclude the right and bottom edges. The checker
flags uniform 3×3 sky patches and single-frame brightness changes outside
both adjacent 16-pixel neighborhoods. The brightness test uses the whole
image for neighboring samples, then scores the 8×8 blocks that intersect
the rectangle. A peak of 35 or more fails. This mode skips the shelf
checks. Avoid camera cuts and fast pans. These tests can miss thin seams.

The `lod-` modes replace the entire frame with a frozen Homeworld sample.
The first such frame synchronously generates a 512×512 area near the camera,
plus one chunk of neighbours on the same face. It includes saved block edits
at capture time. Return to `final` for a frame to discard the sample before
recapturing edits or moving elsewhere. Changing worlds also discards it.
Magenta indicates unavailable data or a different face. Stay inside the
sample for comparisons. The visible outer edge is the end of the sample.

`lod-reference` draws one column per cell with fixed directional lighting,
opaque depth-tinted water and no blending, animation, HUD or sky effects.
Small cutout plants are omitted and solid shapes use full voxels. Replay the
[Pine Bay sample](visual/pine-bay-lod-sample.dsl) to hold camera and daylight
constant. The other views use a single sample per pixel. Decode PNG bytes as
`R + 256*G + 65536*B`. Black is background or no owner.

| Mode | Value |
| --- | --- |
| `lod-depth` | Forward eye depth in 1/1024 block units |
| `lod-material` | Block type, including water |
| `lod-root` | Low 24 bits of the owning root address hash, for visual comparison only |
| `lod-owner` | One plus the row-major index of the source chunk on the current face |

`lod-2`, `lod-4` and `lod-8` force a single representative column per
2×2, 4×4 or 8×8 group. These views deliberately expose losses at mixed
shores and crowns. `lod-adaptive` keeps walls, trees, gaps and mixed tops
at cell resolution. It merges matching caps only when the estimated projected
curvature error is below 1.5 pixels. `lod-level` returns the selected span
1, 2, 4 or 8. `lod-adaptive-depth`, `lod-adaptive-material`,
`lod-adaptive-root` and `lod-adaptive-owner` use the same encoding as their
reference counterparts. Owner IDs identify source chunks, not draw counts.

Run `python3 tests/test_surface_lod_e2e.py` to compare the fixed camera,
[edited bridge](visual/pine-bay-lod-bridge.dsl) and [low return flight](visual/pine-bay-lod-flight.dsl).
The flight scene records color. The test replays it twice with material IDs.

`render subvoxel on` places one interactive 13 × 4.5 block platform on the
Homeworld, anchored at the player's feet and yaw. The player steps back 1.8
physical blocks onto the edge to clear the rock. Use `fly on` over dry open
space with at least one block of clearance underneath. The platform can
intersect terrain. Repeating `on` replaces it. `render subvoxel off` deletes
it. These actions discard the sample's edit history. The sample persists in
V32 across chunk eviction and surface changes. A new world starts empty.

The white outline follows the selected fine cell. `mouse right` removes one
cell. `mouse left` cuts one block of height from the selected tree, or removes
one cell of stone or brick. These samples grant no inventory. `render subvoxel
carve 27 0 -2 43 8 2` opens the window down to the floor. Box coordinates are
local fine cells with inclusive lower and exclusive upper bounds. Empty cuts
and boxes outside `[-52,52) × [-8,48) × [-18,18)` fail. Each cut uses one
`undo` / `redo` step alongside ordinary terrain edits. `render pick` reports
physical distance and the gallery-local face normal for fine hits.

Run `python3 tests/test_subvoxel_interaction_e2e.py` for the [mouse and
collision route](visual/subvoxel-interaction.dsl) and [fresh-process
reload](visual/subvoxel-reload.dsl). The route checks a glass block behind
the window and the same doorway before and after removing the sill.

Run `python3 tests/test_subvoxel_e2e.py` after building the game to replay the
[corner and edge views](visual/subvoxel-gallery.dsl) and check the openings
against the background. The [comparison](visual/subvoxel-gallery.jpg) includes
the window's shadow in the lower right.

`render rock` places a process-local sample in the surface pass.
`X Y Z` is the minimum world-space corner. `SIZE` is the edge in metres
(greater than zero, at most 16). `COUNT` selects one object, a 3×3 grid (9)
or three overlapping grids (27). Each grid is centred on the given object,
with spacing 1.05 times the edge and successive layers toward negative Z.
`v8` fits the original Blender rock to the unit box. `mesh16` and `mesh32`
load baked indexed meshes of the cracked volume. `lod` loads both meshes
once. Each instance starts at 32³ and switches to 16³ beyond five edge lengths
from the camera to the box center. It switches back inside four edge lengths.
The [coastal replay](visual/pine-bay-rock-lod.dsl) visits one intermediate
view from both directions. Diagnostic `MICRO_ROCK_LOD` logs report per-instance triangle
counts for each level and the total buffer payload for both meshes.
`dda16` and `dda32` traverse
the same cells in the fragment shader and require `GL_ARB_gpu_shader5` for
per-sample MSAA. A failed setup reports `rock_experiment_unavailable` and
clears the sample. `render rock off` clears the preview. Shared world meshes stay resident until renderer shutdown.

Normal play places baked cracked rocks on supported, dry Homeworld shelves near
actual sea-level water. The selected shelf, orientation and three-block clearance
are checked against the loaded terrain and are recalculated after terrain edits.
The shared 16³ and 32³ indexed meshes use the terrain lighting and water-depth
passes and cast shadows. Screenshot reports use `render.coastal_rock.visible` for natural main draws.
`site` (face, U, V, radial) and `center` (local XYZ) describe the closest natural
rock, or zeros when none was submitted. The same prefix applies to `previews`
(lit preview draws), `near` (near main draws including lit previews) and `shadows`
(shadow draws including lit previews, zero when the map is reused). Natural rocks
are decorative and have no collision, picking, editing of their own or separate
save data. `render rock lod final` remains a process-local preview of the same
lit, shadowed mesh. Other preview modes keep the diagnostic surface path.

Choose `final`, `normal`, `depth` (radial distance over 16 metres),
`mask` (magenta) or DDA-only `steps` (hit step in green). `timed` keeps fixed diagnostic lighting even for `lod` and adds GPU timestamps. After 120 sample draws it records up to
600 frames and logs `MICRO_TIMER` when replaced or released. Check the count.
Measure whole frames separately with `final` and `stream profile`. `MICRO_ROCK`
logs the additional draws and buffer payload outside terrain counters.

The [coastal rock replay](visual/pine-bay-crag.dsl) checks the support
block with `cell inspect address` before removal and after undo. Several
rocks can remain visible as the nearest one moves. Compare
`render.coastal_rock.site` after each edit and on return. The
[test](../tests/test_coastal_rock_e2e.py) reads screenshot report version 20
and checks `render.coastal_rock.previews` at the waterline and underwater.

```sh
scripts/run-scene.sh --scene-file docs/visual/pine-bay-crag.dsl
python3 tests/test_coastal_rock_e2e.py
scripts/run-scene.sh --scene-file docs/visual/pine-bay-rock-coast.dsl \
  --append-dsl $'render rock mesh32 final 241.1 83.25 269.5 3 1\nscreenshot'
python3 tests/test_micro_rock_e2e.py
```

`water debug` and `water debug through` toggle their current setting when the
`on`/`off` argument is omitted. `start` is valid on the start screen.
`terrain flat` and `terrain varied` select the terrain used by the next
`start`; both commands are valid only on the start screen.
`world seed SEED` is start-screen-only and sets the Homeworld seed the next
`start` uses, which is how a bug report's `world.seed` is reproduced from a
script; `SEED` is an unsigned decimal in `[0, 4294967295]`, where `0` and
`world seed auto` both select the default seed
(`DEFAULT_WORLD_SEED`, `1448040515`). The reply reports the effective selection,
and `world.seed` reflects it only after `start`. A later `world seed` command
fails the current block with `already_playing`. Planet surfaces keep their own
seed: use `surface debug planet STYLE SEED` for those.
`terrain history on|off` is also start-screen-only. It selects V11 historical
deposits (default `on`) or the V10 initial terrain (`off`) for the next new world,
including debug planet surfaces. Use separate runs with identical planet seed,
location and camera for before/after comparisons. The selection is applied after
world reset and before surface contexts or chunks are created. Loading a save
uses the generation version in that save instead of this new-world preference.
`world topology` is a read-only surface-world inspection. It reports the body,
canonical X/Z and longitude/latitude, north tangent sign, longitude and pole
alias checks, unique and duplicate canonical chunk counts, and the most recent
surface rebase event.
`screenshot` first reports
`DEBUG_CONTROL screenshot scheduled`; after the frame capture it reports
`DEBUG_CONTROL capture ok png=PATH report=PATH`. The report is a key/value text
file next to the PNG. Debug-controlled sessions start with the help overlay
hidden so visual captures remain unobstructed.

The following `capture.*` fields in the screenshot report use elapsed milliseconds.

| Field | Measurement |
| --- | --- |
| `capture.prepare_ms` | From the start of an on-demand stdin block to drawing the captured frame. Includes intermediate frames and waits for terrain. All shots within the block share a start time. Omitted outside these blocks. |
| `capture.render_ms` | Drawing the captured frame, including `EndDrawing` and any driver waits. This measures wall time on the main thread. |
| `capture.readback_ms` | Reading the framebuffer, including synchronization and pixel conversion. |
| `capture.encode_ms` | Compressing RGBA pixels to a PNG in memory. |
| `capture.write_ms` | Creating the PNG, writing the bytes, flushing and closing the file. Disk persistence and writing the text report are outside this interval. |

The enclosing [Debug View](development.md#debug-view) request also includes command transport, optional shader changes, diagnostics and the remaining script steps. Readback can include outstanding GPU work. Use a GPU profiler for time on the device.

`map` toggles the surface map
and requires an active surface world. While the map is open, `map zoom LEVEL`
jumps directly to a preset centered on the current view. Levels 1 through 10 cover
`256 * 2^(LEVEL - 1)` chart rows. Opening the map selects level 2. Level 10
shows 131072 rows, roughly 131.1 km from south to north. East-west width
shrinks with latitude. The title reports width at the center parallel.
A closed map returns `map_not_open`. See the [map replay](visual/planet-map.dsl).
Zoom smoothly over the chart with `ui wheel X Y DELTA`. Positive values zoom
in and negative values zoom out. Three notches change the scale by a factor of
two. Fractional notches work too. On the flat chart, each wheel event keeps
the terrain beneath the pointer in place. `ui key page_up`, `ui key page_down` and the plus and
minus buttons zoom by a factor of two around the chart center. Wait for
`!world.map_zooming` after the input frame to sample the new raster.
`ui key c` toggles contour lines. The small key at the lower left reports the
interval. Heavy lines mark every fifth level. Contours follow land, the top
of the selected island, or the cave floor including flooded passages. Gaps,
shaft cells and surface water interrupt the lines. These are interpolations
between samples and can miss narrow features. See the [zoom replay](visual/planet-map-zoom.dsl).
The four chart buttons select surface, islands, upper caves and lower caves.
`ui key right_bracket` cycles forward and `ui key left_bracket` goes back.
`ui click X Y` on the chart away from an existing marker places a survey pin.
The pin stays at the same surface address across layer and zoom changes. Recenter,
pick a globe location or reopen the map to use the new chart center. The pin
is temporary. Named markers still refer to horizontal locations on all charts.
The regional chart reads generated terrain and does not include player edits.
On wide screens the island and cave charts include an east-west section across
65 columns centered on the pin (or the chart center). It spans the current
map width at the selected latitude. Its vertical range adapts to local relief.
The white dot marks the selected cave floor or island top. The line remains
when that layer is missing. Adjacent samples may skip narrow passages.
The island chart shows the highest detached bed at each point. In caves, the
first dry cell is `world.map_span.y` and the ceiling starts at `world.map_span.z`.
A completely flooded interval has no air gap. Both cave charts show the same
interval for a connecting shaft. See the [layer replay](visual/planet-map-layers.dsl).

Use `ui key v` or click **3D** to orbit the regional chart. Drag the terrain,
use `ui key q` and `ui key e` for 15-degree turns, or use `ui key up` and
`ui key down` to tilt between 12 and 78 degrees. The compass tracks north.
The sidebar reports the vertical scale. The east-west axis uses the center
parallel with a minimum of 2% of the chart height near a pole. Use WASD to
pan, the wheel to zoom toward a visible point, or Page Up and Page Down to
zoom around the chart center. The image refits the new vertical range when
zoom settles. Press V again to return to the flat map with its overlay choices.

The 3D view shows the surface, island tops over shaded terrain or exposed
cave floors. Blue on a cave floor means water and gold means a shaft. Cut
sides below the surface and cave floors illustrate the edge of the chart.
Island sides extend to the sampled base. The cave grid marks the chart
footprint. Hover over the mesh for an interpolated elevation. The water
surface is shown on the land chart and submerged floors on the cave charts.
Click the nearest visible top to survey it. Right-click to name a location.
Sky and cut sides do not take pins. On the island chart, select the top of
a suspended bed. Switch to Surface to pin the ground below it. A dashed ring marks a hidden point or a gap in the sampled layer.
Named markers remain selectable in both cases. Rotation and layer changes
reuse the same 64×64 columns. A pin and the geology panel query the exact
site separately, so a narrow passage can appear in the readout even where
it falls between mesh samples. See the [relief replay](visual/planet-map-relief.dsl).
Run `python3 tests/test_planet_map_relief_e2e.py` to check the replay at
1280×720 and 640×480, or supply an existing run directory to check it.

On varied Homeworld terrain, `ui key g` or **Geology** toggles a natural
survey in the map sidebar. Click the chart to compare sites, then click or
drag along the core to inspect a depth. `ui key left` and `ui key right`
move one metre at a time. The color strip shows material and the graph below
it shows hardness. The depth cursor stays put when you switch layers. At zero
depth the sample is at the natural ground, the top island block, or the
supporting rock immediately below a cave floor. The next 64 cells follow the
same column downward, including any gaps or water. A missing layer has no
core. On small windows the sidebar condenses the readings. For a moving
chart center, wait until zooming finishes before reading the new site.
When the chart point coincides with `world.cube_cell`, the surface readings
at 0 and 8 metres match `site.ground` and `site.below`. See the
[geology replay](visual/planet-map-geology.dsl).

Open **Field log** on the chart with `ui key j`. `ui key n` records the pin
(or chart center) on the current layer. A missing layer adds nothing. Repeating
an observation with the same position and name selects its existing marker.
The two cave views share a shaft record. Each name shows the last included
cell, so a cave ending at 116 reads `to 115`. The log lists all markers on
this surface, newest first, including manually named points. `ui key up` and
`ui key down` walk the list. `ui key enter` centers the chart and starts
navigation to the selected point. `ui key e` opens the marker editor, and
`ui key escape` dismisses the log. Observations share the 64 markers per
surface and survive `save` and `load`. Use `marker list` to inspect the
entries and target as in the [field log replay](visual/planet-field-log.dsl).

`map layer liquids` controls the surface chart's water-cave/lava-cavity overlay. `surface debug home` returns to Homeworld using the installed policy.
A fresh Homeworld starts on cube-grid. The planet form
creates a deterministic solid surface for the requested style and seed. These
surface commands use normal chunk teardown and surface activation, and require
the playing screen. `save` and `load` require the playing screen. If writing the save fails,
the command reports `reason=save_failed` and stops the current DSL block.
Capture report format version 19 adds the ship speed, setpoint, braking distance, travelled distance, fuel, three flight flags and the contact and wait counts. Version 18 added `render.coverage.landscape_shadows`, `landscape_triangles` and `landscape_monuments`. Version 17 added `render.coverage.live_pending`. Version 16 added `render.coverage.far_pending`. Version 15 added `render.coastal_rock.*` and embeds `coverage.cube.*` and the committed
`render.coverage.*` snapshot, so a matrix screenshot carries its own
requested/admitted/LOD/visible/drawn evidence.

The [Homeworld windmill replay](visual/pine-bay-windmill.dsl) uses ordinary surface, weather and pause commands. Run `python3 tests/test_windmill_e2e.py` from the project root after building the game. The following values are screenshot report fields only.

| Report key | Meaning |
| --- | --- |
| `render.windmill.visible` | Mills submitted after main view culling. Terrain may occlude them. |
| `render.windmill.shadows` | Mills submitted during this frame's shadow update. Cached shadow frames report zero. |
| `render.windmill.site` | Nearest submitted mill's face, U, V and base radial coordinate. |
| `render.windmill.hub` | Rotor pivot in the camera's local world frame. Keep the camera fixed for comparisons. |
| `render.windmill.angle` | Rotor angle in radians, including the seed-dependent phase. Compare modulo one revolution. |
| `render.windmill.speed` | Wind-driven speed in radians per simulation second. It falls to zero in calm air or a gale. Pausing holds simulation time. |

When no mill is submitted to the main view, site, hub and angle are zero.

`surface pose` places the player at a geographic longitude/latitude (radians),
radial height and yaw/pitch on the active surface. It is intended for
face-edge, pole and cube cross-process scenes where map-coordinate teleporting
would depend on the current local origin.
`surface address` is the cube-grid-native form: `FACE` is `0..5`, `U/V` are
cube face cells `0..262143`, `ALTITUDE` is blocks above the sampled terrain
elevation, and `YAW/PITCH` use the same ranges as `look`. It is rejected on the
legacy backend or when the address has no representable surface pose. This is
the preferred matrix route because it avoids geographic round trips at seams.

`surface monuments` lists the active survey in selection order. Each row gives
a kind, zero-based ordinal within that kind, key, natural ground address, deck
height and width. For a ring, `approach` gives the forest face, U, V and nominal
distance in metres. Flat worlds and other planets have no Homeworld survey.

`surface monument` accepts `ring`, `viaduct`, `foundry`, `machine`, `wreck`,
`citadel` or `spire`. Both triples are positions in metres from the deck centre.
X runs across the structure, Y points up at the centre and Z points inward
from the approach. The first triple places the player's feet. The second
sets a sight line from that point using the local vertical at the actual
observer. Use `fly on` before positioning in open air. A move can change which
site is nearest. [The survey replay](visual/planet-survey.dsl) checks that
loading a save restores the first site's identity and position.

Only V32 world saves are supported. The `TOPOL002` header records independent
Homeworld and planetary topology descriptors. The core stores a canonical
`SurfacePose` and a `CUBADDR2` block of complete `WorldBlockAddress + WorldCell`
edits. V31 and older, missing/invalid topology metadata are rejected before
applying state. Cube topology is installed from the header during the load
transaction, so a cube save is loadable in a fresh process. A V32 header that
records legacy topology for Homeworld is rejected; planets may still record
legacy topology. A failed `load` reports the cause in
`DEBUG_CONTROL load result=Load failed: ...` and stops the current block with
`DEBUG_SCRIPT error ... code=callback ... load_failed`. When testing rejection
over stdin, wait for both replies and send state assertions in the next block. Late
payload errors restore the full V32 checkpoint. Neither failed path deletes the
file or resets caller clocks/input.
`make test-surface-topology-e2e` runs these checks in a temporary directory.
The topology fields are read-only. Neither travel command changes the
installed policy. V32 rejects a legacy Homeworld. Default planets use legacy-map/1.

`map`, `map zoom`, `map layer liquids`, `view`, and `look` report their resulting state in
their `DEBUG_CONTROL` reply; they do not currently expose dedicated typed
resolver fields. Use the reply for a command contract assertion, then use
`status` when a frame-level snapshot is needed (`third_person` is included
there). `surface debug` reports the active world and seed and should be
followed by `wait until stream.surface_ready` before querying the new surface.

While a surface is active, the hydrology bridge samples the same canonical
128-block region as the weather and radiation runtimes. A useful readiness
check is `wait until hydrology.active timeout 300`; outside a surface (or in
the Nether) all hydrology fields return inactive defaults. The runtime is a
32x32 coarse grid (4 metres per cell), so its values describe catchment-scale
water and sediment rather than individual voxel-fluid blocks.

The map's `GLOBAL SURFACE` globe can be left-dragged to rotate. Clicking a
visible point focuses the regional map on that spherical location. Clicking
a raised marker centers the chart on its saved cell and toggles navigation.
A marker hidden behind the sphere cannot be selected. `ui click X Y` uses the
same map press and release handlers. The [1280 by 720 replay](visual/planet-map.dsl)
checks the direction on both maps and repeats the survey after a save and load.

### Streaming

```text
stream profile
stream wait [FRAMES]
stream audit [RADIUS]
stream audit at X Y Z [RADIUS]
```

`stream wait` defaults to 300 frames and accepts 1-3,600. In
`--debug-simulate` it waits for `stream.surface_ready` at the player's
current position on two consecutive frames in an active surface world.
Its result includes `scope=terrain` and `missing_surface_chunks`. This
checks terrain loading for collision and makes no claim about drawing.

In a graphical session on legacy-map it
records the player's starting chunk and section, then waits for the surrounding
3x3x3 section region to reach the `ready` or `implicit` pipeline stage for two
consecutive frames. On cube-grid it waits for physical coverage evidence with
local terrain and visual readiness, no pending/missing admitted columns, and no
target-LOD gaps for two consecutive frames. Global generation/mesh queue counts
are diagnostics only. The start and result replies look like:

```text
DEBUG_CONTROL stream wait started timeout_frames=300
DEBUG_CONTROL stream wait result=settled elapsed_frames=... focus=... pending_local_sections=0 first_pending=... pending_stages=missing:...,gen_wait:...,gen:...,dirty:...,mesh:... pending_gen=... pending_mesh=... pending_mesh_snapshot_bytes=... missing_surface_chunks=...
```

If the local region is not settled by the timeout, the result is
`result=timeout`, the current DSL executor is aborted with a timeout error, and
the rest of that block is not executed. `first_pending` identifies the first
unsettled section, while `pending_stages` splits the count by missing section,
generation wait, active generation, dirty mesh, and active mesh work. The wait
actively requests its fixed starting 3-by-3-by-3 section window on legacy-map. Both backends require a playing surface world and reject overlapping waits and audits.
`stream audit` uses legacy-map chunk coordinates. On cube-grid its lookup can report missing chunks even after a successful wait. Use `stream wait` with `stream.cube.*` and `render.coverage.*` to check physical coverage and drawing on the same observation.
On legacy-map, `stream audit` scans a radius
around the player (default 2, range 1-4), or an explicit block coordinate; its
result includes issue counts and can report `stale_rerun_required` when chunks
changed during the scan.

### Movement and input

```text
teleport X Y Z YAW PITCH
look YAW PITCH
look delta YAW_DELTA PITCH_DELTA
look at X Y Z
look monument KIND INDEX X Y Z
input FORWARD STRAFE VERTICAL SPRINT FRAMES
input manual|scripted
fly on|off
mouse left
mouse right
ui click X Y
ui wheel X Y DELTA
ui key KEY
```

`pause on` opens the ordinary pause menu while playing, and `pause off`
closes it. This is useful for deterministic menu screenshots and assertions.
While piloting, pausing and opening the surface map freeze the flight and
preserve `player.velocity`. Tab releases the pointer while flight continues.

Run `tests/test_camera_motion_e2e.sh` to replay a walk,
sprint, jump and third-person ground obstruction on flat terrain. Compare
`camera.fov` with the resting value at the same altitude. Ground speed adds
up to 4° and landing briefly narrows the field of view. A slight roll around
the sight line follows each stride, preserving the eye position and manual
aim. Pausing freezes these effects. In third person, looking up brings the
camera closer to the player as soon as the ground obstructs it. It eases
back to its usual distance when you look level again. The replay checks
`camera.position` and `camera.inside_solid` during this turn and compares
the rendered sight line with the manual aim in both screenshot reports.

Press F2 on Homeworld while walking or piloting to detach the camera.
WASD moves along the image's right and viewing directions, Space and left Ctrl
move radially, mouse or arrow keys aim, and the wheel changes the vertical
field of view. Q halves speed, E doubles it, and left Shift temporarily
multiplies it by four. Press R to reset, F1 for controls, F10 to capture,
and F2 or Escape to return. The HUD and player camera return to their prior
settings. The controls strip stays out of captures. The camera can pass
through solids. Simulation and gameplay input pause, while streaming follows
the lens. Menus and transitions prevent entry.

`photo on` takes the current camera as the reset point. `photo move` applies
metres once along screen right, radial up, and the viewing direction (including
pitch). Each argument accepts ±1,000,000 m. Radial altitude stays between
−16,384 m and the 400,000 m launch boundary. `photo look` uses absolute yaw and pitch in radians
like the player, with pitch limited to ±89.5° near vertical. `photo fov` accepts
5–120°, and `photo speed` sets the base speed to 0.25–2048 m/s, initially 16.
`photo reset` restores the entry view, default speed and neutral lighting.

To compare the same composition under different lighting, press F1 and use
1/2 to decrease/increase direct sunlight (0–2×), 3/4 for additional fog
(0–2 optical depths per kilometre), and 5/6 for exposure (−1 to +1 EV).
Each press changes the value by 0.125. For example, `photo light 0.5`
halves the direct lighting scale, `photo fog 0.125` adds haze even in clear
weather, and `photo exposure -1` halves the exposure. The renderer still
applies its normal brightness limits and altitude-dependent sunlight.
These commands set absolute values for the current shot. Use `0` or
`photo neutral` to clear the adjustments while preserving the lens and pose.
Leaving photo mode also clears them. The screenshot report records the three
`camera` fields above so the same settings can be replayed. Cloud transitions
can still fade between shots even while the simulation clock is paused.
See the [fixed-camera lighting comparison](visual/planet-photo-tuning.dsl).

Scripted sessions use these commands without reading mouse movement.
`input manual` enables manual control. While detached, use screenshot, status, UI input, rendering, time
and weather presets and photo commands. Other game mutations are rejected.

After moving, wait at least one frame and check `camera.surface_ready`.
`stream.surface_ready` still describes the player. `photo off` redirects loading
back to the player. Wait until `!camera.returning` before resuming scripted
motion. See the [photography replay](visual/planet-photo.dsl).

`hud visible off` hides the HUD, interaction guides, crosshair, navigation,
menus and plugin overlays in gameplay. Input and simulation continue. Restore
these with `hud visible on` before interacting with a menu. The setting is
local to the running process and preserves the F3 choice.

`hud debug on` and `hud debug off` toggle the F3 diagnostics overlay while
playing. Enabling it closes the F1 help panel, matching the keyboard shortcut.
Use `hud debug on` followed by `screenshot` to capture a readable diagnostic
frame without synthetic key input.

The [ocean swim replay](visual/planet-swim.dsl) uses the ordinary player
controller with `fly off`. In torso-deep water, hold Space to surface or left
Ctrl to dive (`VERTICAL` +1 or −1). Swim forward while looking down to dive,
or level the view to glide at depth. Small pitch changes stay level. Shift
speeds up horizontal strokes. Moving against a low bank while holding Space
lets you climb out if the path above it is clear. With no input, the current
carries you and buoyancy brings your eyes just above calm water. When only
your feet are submerged, walking and jumping retain their usual controls.

On foot, face a rough or porous rock wall and hold W + Space to climb.
Stack Wood Lattice blocks for a faster ladder. Keep W held and switch from
Space to left Ctrl for a controlled descent on either surface. A/D moves
sideways. Release either required key or turn away to resume free movement.
Foot contact with water disables climbing. Glass, ice, polished marble and
unloaded cells offer no grip. Walk normally up and down slabs and stairs.
The [climbing replay](visual/planet-climb.dsl) uses `input 1 0 1 0 220`
to ascend and `input 1 0 -1 0 36` to descend.

Movement components are in `[-1,1]`; `SPRINT` is `0` or `1`; scripted input
lasts 1-600 frames. Debug sessions default to `input scripted`: when a scripted
window expires, physical keyboard/mouse movement remains blocked, even after
script EOF. Use `input manual` to hand movement and mouse-look back to the
player, including F floating mode and ship controls. Either mode command clears
pending player/ship input windows. Later explicit input windows still take
precedence, then return to the selected mode. `input scripted` restores test
isolation. `player.manual_input` reports whether physical navigation is enabled;
ordinary pause menus and cursor-release state still apply.
`fly on` enables the ordinary floating movement state and clears vertical
velocity; `fly off` restores gravity-driven movement. Unlike `pause on`, it does
not open a menu, so deterministic matrix screenshots can hold a chosen altitude.
Scripted movement commands are staged at render-frame boundaries and applied by fixed simulation ticks; look and edge actions are consumed only once across catch-up ticks.

Teleport coordinates are finite and bounded to +/-1,000,000,
yaw to +/-1,000, and pitch to [-1.45, 1.45]. Absolute look uses the same pitch
range; relative look deltas are bounded to +/-1,000 and the resulting pitch is
clamped. `look at X Y Z` computes yaw and pitch from the player's eye height,
which makes `teleport X Y Z 0 0` followed by `look at ...` a reliable way to
frame a structure without hand-calculating angles.

`look monument KIND INDEX X Y Z` aims once at a physical point measured in
metres in the same local frame as `surface monument`. It keeps position,
velocity and thrust inputs. The origin of the sightline is the player's feet
so a pilot can aim the ship's flight path at a deck. The reply reports the
current local position, heading and pitch. The usual pitch limits apply.
An unavailable site or a coincident target leaves the view unchanged and
stops the block with `look_monument_unavailable_site` or `look_monument_invalid_direction`.
The [cavern replay](visual/planet-cavern-bank.dsl) descends through a shaft, lands beside the lake and returns to the surface. Run `python3 tests/test_planet_cavern_bank_e2e.py RUN_DIR` with its 16∶9 clear-sky captures to check touchdown, the walk and three views where the rock should hide the sky. Dark gaps may escape this check. The [coast replay](visual/planet-littoral.dsl) checks the inlet waterline and dry ledge. The [habitat replay](visual/planet-terrain-site.dsl) compares `site.*` with generated vegetation using assertions alone.

The [island survey](visual/planet-archipelago.dsl) captures five matching pairs of colour and clay frames. Run `python3 tests/test_planet_archipelago_e2e.py RUN_DIR` to compare the cameras and coverage. The moving replay uses `--trace-frames` with `visual/planet-shelf-flight.dsl`. Run `python3 tests/test_planet_flight_trace_e2e.py --route shelf RUN_DIR` to check the hull, camera and tile counts between its 22 captures.

To check an existing `--trace-frames` recording, run
`python3 tests/test_planet_flight_trace_e2e.py --route grand RUN_DIR`.
The verifier matches all 93 captures to their rendered frames and checks
both flights and the walks after disembarking. Select `--route expedition`
for the shorter two-flight route with 76 captures, or `--route shelf`
for the single island flight with 22 captures. The default is `shelf`.
Omit `RUN_DIR` to record the selected route with a trace. Running
`python3 tests/test_planet_grand_expedition_e2e.py` alone records images without
a trace. Pass the traced run directory to that script to check the route
and paired cameras on the same flight.

The [continuous expedition](visual/planet-expedition.dsl) starts on foot in
a forest, crosses the opening from both sides and lands inside a pylon.
The pilot walks on the deck, boards the same ship, climbs to 304 km and
returns to the original clearing. Run all 76 checkpoints with
`scripts/run-scene.sh --timeout 2200 docs/visual/planet-expedition.dsl`.
Pass the resulting run directory to `python3 tests/test_planet_expedition_e2e.py`
to check positions, contacts, fuel and coverage at the recorded frames.

The [mountain detour](visual/planet-grand-expedition.dsl) passes under a
floating shelf, follows a dry gorge between two mountain spurs and climbs
above a snowy peak before entering the ring. The pilot looks back from
inside the gorge and again at its upper lip. `test_terrain_cube` samples
101 cross sections along one kilometre of the gorge. Both sides rise more
than 500 m above the channel at every section. The flooded tectonic rift
has a separate terrain test. The same ship completes both flight legs.
Run `python3 tests/test_planet_grand_expedition_e2e.py` to capture 79 views
and 14 matching clay views. Supply a run directory to check an existing replay.

The [rift flight](visual/planet-rift-flight.dsl) starts with a single
`surface address` and `ship begin` above a generated lake. It holds 2145 m
for 2.73 km, then turns to look back. The same sun angle and clear weather
let `weather cloud cumulonimbus 1 36000` isolate the cloud over the gorge.
Run `python3 tests/test_planet_rift_flight_e2e.py` to capture 11 views or pass
an existing run directory. The check compares the two banks in clay, the
contrast of the left wall with and without cloud, and the ship's progress,
contacts and waits. `make test-one TEST=test_terrain_cube` checks the water,
clearance and flanking rock columns along this route.

`mouse left` and `mouse right` inject one button-press edge through their normal
interaction paths. For `mouse left`, the `status` reply includes the debug frame
at which the edge was queued, handled, committed with `SetBlock`, and observed
in the uploaded section mesh. The typed fields
`interaction.mouse_left_press_frame`, `interaction.mouse_left_handle_frame`,
`interaction.mouse_left_set_block_frame`, `interaction.mouse_left_mesh_frame`,
and `interaction.mouse_left_mesh_ready` expose the same lifecycle for DSL
assertions; `mouse right` is also exercised by the gallery replay.

`ui click X Y` injects a one-frame primary-button press at UI coordinates on
either the start screen or while playing. It runs through the same unified UI
event route as a physical pointer without calling the platform mouse APIs.
While playing, the route checks the import dialog, pause menu, Escape-to-pause,
the file-drop and `I` import shortcuts, then gameplay, in that order. A click
outside the import dialog is consumed by the modal and does not leak into
gameplay.

`ui wheel X Y DELTA` injects a pointer move and wheel event together through
the UI input source. The coordinates have the same limits as `ui click` and
DELTA is a finite nonzero number of notches. The command does not click.
`ui key KEY` injects one key-down/key-up pair through that same route. `KEY` uses
the stable names exposed by the input layer, such as `i`, `escape`, `enter`,
`tab`, `left_bracket`, `right_bracket`, and `kp_add`. An unknown key reports
`invalid_ui_key`; accepting the token in the parser is not enough to dispatch
it.

In `--debug-simulate`, `ui key enter` starts the selected world. On the
start screen `tab` focuses or leaves the seed field, `backspace` edits a
focused seed and `escape` quits. During play `escape` pauses the game.
While paused either `enter` or `escape` resumes it. During a landing
transition `escape` and `e` finish the approach without opening the pause
menu or exiting the ship.

Simulation also routes the hotbar (`0`–`9`), scope (`t`, `h`), pointer
capture (`tab`) and flight controls (`e`, `x`, `left_shift`, `r`, `f`,
`q`, `g`, `u`). These keys retain their gameplay conditions. For example,
`g` requires control of the ship. A recognized key outside the supported
set for the current screen reports `simulation_key_unavailable` before
queueing an event. Use `input` and `ship input` for sustained motion.

Compare click results with `ui.pointer_*`, `ui.start_*`, `ui.import_*`,
`ui.screen_*`, `ui.render_*`, and `ui.scale_*` when diagnosing compositor scale
or coordinate mismatches. The `status` reply also includes the latest pointer,
hit state, import-dialog state and button centers, window dimensions, DPI scale,
focus, and physical primary-button state.

Wayland may finish sizing or DPI-scaling the window after the first debug
frames. For a layout-relative click, wait for `debug.frame`, then interpolate
the shared Start-button center instead of hard-coding pixels:

```text
wait until debug.frame > 3 timeout 10
ui click ${ui.start_center_x} ${ui.start_center_y}
wait until game.screen == "playing" timeout 120
```

Import-dialog controls use the same current-window layout as drawing and hit
testing. This avoids hard-coded pixel offsets after Wayland resizes the window:

```text
ui key i
wait until ui.import_open timeout 60
ui click ${ui.import_plus_center_x} ${ui.import_plus_center_y}
wait until ui.import_max_blocks == 80 timeout 60
ui click 0 0
assert ui.import_open && ui.import_max_blocks == 80
```

### Fluids

```text
fluid inspect
fluid inspect X Y Z
fluid set X Y Z VOLUME
fluid step TICKS
```

`fluid inspect` without coordinates samples the player cell. `VOLUME` is
0-255; `TICKS` is 1-1,000,000. `fluid set` and `fluid step` require an active
surface world.

Fluid mutations also require a generated terrain section. An absent section
is treated as unknown until terrain generation confirms its contents; generated
empty sections can receive water without allocating block storage in advance.
Edited water at a section boundary resumes flowing when the adjacent section
finishes loading. Saved water is applied after that section's terrain baseline.

The submerged water-wall regression uses the original position and viewing
direction, activates water above an ungenerated section, then descends and
repeats the check after save/load:

```sh
make
bash tests/test_water_section_e2e.sh build/normal/voxelcraft
# Optional single-worker run:
WATER_SECTION_WORKERS=1 bash tests/test_water_section_e2e.sh
```

The script keeps its screenshots, reports and trace in the printed temporary
directory. Both captures must show full local water volume and zero internal
water triangles in the player's section.

### Block catalog and gallery

```text
block inspect NAME_OR_ID
block set X Y Z NAME_OR_ID
block gallery X Y Z
cell inspect X Y Z
cell inspect address FACE U V RADIAL
undo
redo
```

Water is stored as a finite volume in an air cell. `block set X Y Z Water`
reports success when the resulting cell contains water, even though its solid
block type remains Air. Empty `flora near` results expose `none` for nearest
structure fields.

`block inspect` accepts a stable numeric ID or a canonical block name;
spaces, hyphens, underscores, and letter case are equivalent. It reports the
resolved ID and name, face textures, render shape, collision, translucency,
material response, and Stage 05 membership. `block set` resolves the target through the active `SurfaceContract`; physical cube cells record a volume-preserving cube edit in the shared undo history, while the legacy map backend keeps the ordinary persistent `SetBlock` path. It requires the target cell to be loaded, reads the result back through the contract, and reports the submitted coordinate plus its canonical spherical cell.
The address form reads the exact surface cell on the active body. Use `wait until cell.known` when streaming is still in progress. It accepts only a valid address: `FACE` is `0`-`5`, `U` and `V` are `0`-`262143`, and `RADIAL` shares the block-coordinate range of `cell inspect X Y Z`. An out-of-range address does not parse, so the DSL reports an unknown command instead of reaching the surface contract; a valid address that the active body rejects replies `DEBUG_CONTROL cell inspect error reason=invalid_address` and fails the block.
`cell inspect` resolves the target through the active `SurfaceContract` and
reports block plus authoritative water volume, submerged state and plant flood
tolerance. `undo` and `redo` apply the ordinary volume-aware edit history. It is
intended for deterministic seam/pole and save/load checks. `block gallery` requires an active
surface world and a fully loaded 14-by-3 region beginning at `X Y Z`. It first
validates the entire bounded region, then places all 26 Stage 05 blocks in
geology, biogenic, and fire-residue rows as one undo group. A failed validation
or mutation leaves no partial gallery.

### Flora catalog, sampling, and gallery

```text
flora inspect NAME_OR_ID
flora sample X Z
flora gallery X Y Z
flora near [RADIUS]
```

`flora inspect` accepts a numeric taxon ID or a common/scientific name, with
spaces, hyphens, underscores, and letter case treated equivalently. It reports
the common name, scientific name, family, growth form, succession stage,
temperature/moisture/light niche, elevation and slope limits, size, wind and
fire traits, and the primary/accent blocks. The 13 Earth taxa are used only on
Homeworld; alien planets retain their exobiological archetypes.

`flora sample X Z` evaluates the deterministic Homeworld habitat at a column,
including biome, substrate, climate, slope, fire-recovery stage, selected tree,
and understory taxon. It does not mutate the world. `flora gallery X Y Z`
requires an active surface world, an accessible Y coordinate, and a fully
loaded, empty bounded region. It validates every trunk, canopy, and understory
cell before placing six distinct tree forms and seven ground plants as one
undo group. A failed validation or mutation leaves no partial flora gallery.
`flora near [RADIUS]` lists canonical loaded flora structures whose root lies
within the player's horizontal radius. `RADIUS` defaults to 32 and accepts
1–256 blocks. Each item reports taxonomy, root, bounds, primary/accent blocks,
wind response, owning chunk and active LOD. The scan skips duplicate or stale
chunk aliases so one seam-crossing tree is reported once. Cube-native items
report `root_address=FACE,U,V,RADIAL` and `local_bounds=MIN_U,MIN_Y,MIN_V,
MAX_U,MAX_Y,MAX_V`; legacy items retain `root=X,Y,Z` and `bounds=...`.
A following `flora near scan` row reports loaded chunk count, all structure
copies, cube-native copies, root-chunk aliases, and the nearest cube root's
local distance and address. This separates duplicate seam copies from unique
roots when diagnosing cube content.

The deterministic Hyprland tree route is
`make test-cube-tree-generation-e2e`. It samples the ground at `0,156930,147781`
on seed `1448040515` and checks that the first Scots pine log is at
`site.ground_y + 1`. The scanner and a screen pick must identify the same tree.
The capture report must include flora draws and triangles. Two further stops
check waterlogged moss and dry leaf litter against their own local ground.

Run `python3 tests/test_home_tree_wood_e2e.py` for the [Pine Bay harvest and
return flight](visual/pine-bay-tree.dsl). A natural wood hit has both
`target.subvoxel` and a valid `target.address.face`. The address identifies
the log to harvest, including when a branch extends outside that cell.
Left click collects one log. A trunk cut also clears the upper trunk and all
branches and leaves belonging to the same root. A branch cut affects just
the selected log. Undo consumes one log and restores the entire cut. Redo
returns the log and repeats the cut. Right
click uses regular block placement. The gallery keeps its own carve controls.
The replay checks the narrow trunk, the solid stump, coverage on the flight
and the visible gap after returning and loading the save.

### Atmospheric layers

`atmosphere.*` samples the player's current height. `weather.temperature_k`
and `weather.pressure_atm` remain the regional **surface** weather sample.
Outside a surface scene, in the Nether, or above the simulated exosphere,
atmospheric pressure/density are zero and the layer is `Vacuum`.

Homeworld uses one metre per radial block above sea level at Y=80. The
five layer bases are Y=80, 11080, 51080, 86080 and 500080. Vacuum begins
at Y=1000080. The debug teleport command accepts a vertical coordinate
up to ±1100000 for sampling the full column while paused. Other planets
retain the compressed corridor above Y=274.

A reproducible Hyprland check covering all five layers, ascent/descent and
screenshots is available with:

```bash
make
bash tests/test_atmosphere_e2e.sh build/normal/voxelcraft
```

For manual inspection, use the project DSL, for example:

```text
start
pause on
teleport 0 295 0 0 0
assert atmosphere.layer == "Stratosphere"
assert atmosphere.pressure_atm < 0.25
assert atmosphere.density_kg_m3 > 0
```

See [atmosphere-model.md](atmosphere-model.md) for the physical assumptions,
planet composition rules, and the boundary between column physics and the
renderer.

### Weather and climate

```text
weather inspect
weather force PHENOMENON INTENSITY FRAMES
weather cloud GENUS COVERAGE FRAMES
weather cloud clear
weather tornado force INTENSITY FRAMES [DISTANCE]
weather tornado clear
weather fire ignite X Y Z INTENSITY
weather fire suppress X Y Z RADIUS [AMOUNT]
weather fire clear
weather clear
weather damage on|off
weather step TICKS
```

`weather inspect` reports the local climate regime, temperature, pressure,
humidity, wind, visibility, all precipitation phases, optical phenomena, and
environmental-effect counts. `weather force` bypasses natural eligibility and
rarity for deterministic testing. `INTENSITY` is 0-1 and `FRAMES` is
1-36,000. Multiword phenomena use hyphens or underscores, for example
`heavy-rain`, `freezing_rain`, `strong-wind`, `dust-storm`, `heat-wave`, and
`cold-snap`. The complete set is `clear`, `cloudy`, `fog`, `frost`, `drizzle`,
`showers`, `heavy-rain`, `thunderstorm`, `lightning`, `sleet`,
`freezing-rain`, `hail`, `snow`, `blizzard`, `strong-wind`, `dust-storm`,
`heat-wave`, `cold-snap`, `rainbow`, and `aurora`.

The `radiation.*` values expose the bounded radiation column that feeds the
local climate sample. It advances on the same fixed simulation clock as the
rest of the world, and is rebound whenever the active surface or canonical
128-block region changes. `radiation.active` is false until the first valid
column step for that binding; while inactive, temperatures, flux, equilibrium,
and step count resolve to `0`, and `radiation.region_x/z` resolve to `-1` when
there is no active surface. Space, Nether, and other non-surface contexts do
not retain or expose the previous surface column.

Forced weather is runtime-only and is never saved. `weather clear` returns to
the natural field and clears separately forced cloud and tornado state.
`weather cloud` forces
one WMO cloud genus without replacing a forced weather phenomenon; `COVERAGE`
is 0-1, `FRAMES` is 1-36,000, and `weather cloud clear` restores natural cloud
classification. The accepted genera are `cirrus`, `cirrocumulus`,
`cirrostratus`, `altocumulus`, `altostratus`, `nimbostratus`,
`stratocumulus`, `stratus`, `cumulus`, and `cumulonimbus`. Cloud forcing is
also runtime-only. `weather inspect` reports the dominant and present genera,
the selected renderer layers, each layer's coverage, base, and thickness, and
`cloud_reference_y`. Layer bases are offsets above this fixed datum. The datum
does not follow terrain under the camera, so climbing a mountain can enter or
rise above clouds. Natural cloud bases can still change with weather. Varied Homeworld terrain
uses metres for base and thickness. Flat worlds and visited planets use
compressed render heights. Forced weather calculates the lifting condensation
level from temperature and dew point before applying the genus limits.
`make test-cloud-altitude-e2e` verifies the fixed datum on Wayland and checks
[the tidal shelf](visual/pine-bay-clouds.dsl) for clearance above the shore in
cumulus and heavy rain. The debug HUD shows the same world Y as
`weather.cloud_bottom_y`. In screenshot reports, `weather.cloud_base_height`
is the lowest layer's offset above `weather.cloud_reference_y`.

Forcing clear weather changes the target immediately. Clouds from the previous
weather can still fade across the sky after terrain streaming finishes. The
[forest cloud flight](visual/pine-bay-cloud-flight.dsl) waits for both
`weather.cloud_layers == 0 && render.cloud_layers == 0` before capturing the
clear skyline. The render count excludes compressed cloud layers and distant
planets seen from space.

`weather tornado force` creates a deterministic tornado downwind of the player
without weakening natural formation thresholds. `INTENSITY` is 0-1, `FRAMES`
is 1-36,000, and optional `DISTANCE` is 8-160 world units (default 48). The
forced event uses the normal forming, intensifying, mature, and dissipating
lifecycle as well as the normal force, terrain, debris, funnel, and audio
paths. `weather tornado clear` removes only the tornado, preserving separately
forced weather and cloud state. Tornado state is runtime-only and is not saved.
`weather inspect` reports its phase, center, distance, intensity, radius,
funnel height, maximum wind, remaining frames, damage, and debris counters.

`weather fire ignite` applies a debug ignition source to a loaded flammable
block. `INTENSITY` is greater than 0 and at most 1; the normal fuel-moisture,
flammability, saturation, and active-fire-cap checks still apply. Repeating the
command at an already burning cell strengthens that fire without creating a
duplicate record. `weather fire suppress` cools loaded fires within a spherical
`RADIUS` of 0-64 world units. `AMOUNT` is greater than 0 and at most 1, defaults
to 1, and uses the same continuous moisture/cooling path as rain and nearby
water. A valid suppression with no fire in range succeeds with `affected=0`.
`weather fire clear` removes active fires while retaining burn history and all
forced weather, cloud, and tornado state. Inspect and typed fields expose the
nearest fire, local exposure, lifecycle counters, burned blocks, recovery
records, and bounded-drop counters. Screenshot report schema 12 records those
values plus the same-frame fire snapshot count, plume wind, haze, and graphics
quality budgets used for rendering, as well as the latest flora sample and
gallery state.

`weather damage off` restores reversible weather-owned
snow/ice and clears active weather fires; it changes the current game setting,
but debug runs do not save settings on exit. `weather step` advances
environmental effects by 1-100,000 fixed 2 Hz ticks without advancing world
time. Each affected column uses its own weather at that current world time;
forced/manual weather applies uniformly. Inspect, force, and step require an
active surface world.

Each impact tick advances every existing record on the active surface: up to
1,024 surface records, 256 loaded fires, and 512 burn-recovery records. These
capacity limits bound the work without slowing the simulation as records fill
up. New surface discovery remains limited to eight columns per tick. Newly
spread fires start advancing on the following tick. Unloaded fires and records
on another surface remain paused; unloaded weather-owned snow/ice retains its
ownership until its melted block can be restored safely. See
[weather simulation](weather-simulation.md) for clock and persistence details.

### Geology, ash layers and lava products (G1–G3 / P0)

```text
geology inspect
geology vents
geology find
geology locate FACE U V
geology deposition test slope|basin|overflow|cooling
geology deposition mountain
geology enabled on|off
geology force eruption INTENSITY TICKS
geology stop ID
geology step TICKS
geology deposit ash|basalt|silicic|scoria|pumice X Y Z UNITS
geology inventory ash|basalt|obsidian|scoria|pumice|rhyolite BLOCKS
```

G2 adds finite lava inventory, 10 Hz lava cells, thermal cooling, partial solid
overlays and full-cell basalt conversion. G3 adds fixed-step water contact: finite
water is atomically consumed only after a lava energy parcel commits; procedural
ocean cells remain full and count external reservoir supply. Replies include `lava_physics=1`. The red vent, ash column, sparks and
lava cells are drawn from the same saved state without consuming physics randomness.

`geology find` searches deterministic mountain definitions on the current planet,
selects the nearest center above sea level, and creates no runtime record.
Check `geology.terrain_found` (bool) before using `geology.terrain_position`
(vec3, local X/Z and outlet Y), `geology.terrain_radius`,
`geology.terrain_height` (model relief), and `geology.terrain_crater_radius`
(numbers in blocks). Results are scoped to the current body and seed;
repeat the command after changing surfaces. `geology.terrain_ground` returns
the procedural surface height under the current player column, independently
of discovery. Homeworld is unsupported. Disabling activity leaves the generated
mountain in place.

`tests/scenes/volcano_terrain.dsl` verifies the crater/rim height difference,
natural vent alignment, eruption and save/load, and captures two actual game
views using `view distance 12`.

To open a **playable volcano mountain**, run from the repository:

```bash
bash scripts/run_volcano_mountain.sh
```

The launcher builds the game and uses a new `/tmp/voxelcraft-volcano-play.*`
directory for its world, settings, log and screenshots. It runs
`tests/scenes/volcano_live.dsl` and leaves the window open for normal movement
and interaction. Its final `input manual` explicitly releases the debug input
lock; EOF alone does not do that. The E2E harness appends `exit 0` only to its temporary copy when
running `bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_live`.

The live scene loads a natural mountain, discovers its central vent, advances
one eruption through the ordinary runtime, checks outward flow, solidification,
volume conservation and save/load continuation, then hands control to the player
with activity enabled. It does not import an H0 snapshot or place lava on the
slope. `force` only starts the event early; ordinary play uses the dormant/unrest
clock. Generated V10 mountains have a seeded breach: an inner sill followed by
a descending channel. This stage supports breached craters, not large sealed
lava lakes. Natural vents start with 4096 blocks of finite inventory, supply up
to four blocks/second, and erupt for 900–1200 active seconds; diagnostic forced
vents retain their smaller inventory/rate. Buried lava loses less heat than
exposed lava. A source can supply above its filled lava column; a cold rock
committed at the outlet raises that outlet. Player caps still block supply.

`geology.flow_radius` reports the farthest current-body liquid cell's horizontal
distance from the nearest vent, in map blocks (zero if absent). It is a spatial
diagnostic, not source provenance when several flows coexist. `geology inspect`
prints this distance, supplied/solidified block volumes and runtime cell counts.

The older `volcano_mountain.dsl` remains a separate frozen-snapshot diagnostic:

`geology deposition mountain` requires an unedited planet, no lava/ash records,
and a current `geology find` result. The fixed showcase uses `desert 1234` and
selects a naturally generated mountain of radius about 112 and relief about 70
blocks (the command accepts radius 110–115 for this particular source/domain
layout). The mountain comes from ordinary terrain generation, not block edits.
The scene disables geological activity in its isolated settings so spontaneous
events cannot change the snapshot during inspection.

A bounded 128×128, one-block-resolution H0 grid uses the top occupied block
of each loaded column on the western slope and runs 5,000 steps. An unloaded
column stops the command before any deposits are placed. Two explicit
upper-flank sources, 30 blocks west and 12 blocks north/south of the center,
supply older and recent flows (2,160 blocks
total). Only the resulting deposits are imported as blocks and fractional
thermal overlays. The command rejects touched model boundaries or excess
runtime capacity before importing. The existing lava budgets are unchanged.
Rendering, collision, collection and save/load use the ordinary world systems.

This is a **fixed historical snapshot on a natural-size mountain**. The scene
keeps ongoing activity disabled; it is not planet-wide historical generation.
Thin deposits are quantized
down to 1/1024 block, with `quantization_loss` reported separately from model
conservation errors. Fully ambient-cooled whole deposits become basalt blocks;
other deposits retain their energy and partial liquid/solid state. The reply
reports block/overlay counts, liquid/solid totals, boundary volume and errors.
The existing `geology.deposition_*` supply, retained, phase and error queries
describe the model before quantization. A failed placement reports
`mountain_import_failed_partial_world`; restart the isolated demo in that case.

`geology deposition test slope|basin|overflow|cooling` runs an isolated H0
four-column fixture in the game process. It works on the start screen, needs no
loaded world, and changes neither terrain nor runtime geology. It runs at most
1,100 fixed model steps synchronously and destroys the model after collecting
results. `slope` supplies one block at the top; `basin` supplies 0.5 below a
one-block saddle; `overflow` adds four blocks after 100 steps; `cooling` cools
one block on the slope. The first three fixtures disable cooling to isolate flow.
These are synthetic model tests, not mountain generation or game screenshots.

Each checkpoint prints `DEBUG_CONTROL deposition` ledger fields and four
`DEBUG_CONTROL deposition_cell` rows (ground, volume, liquid, solid depth,
surface and temperature). Query the most recent result with
`geology.deposition_ready` (bool), and numeric `geology.deposition_supplied`,
`deposition_retained`, `deposition_liquid`, `deposition_solid`,
`deposition_volume_error`, `deposition_energy_error`, `deposition_outlet`
(last-column volume), and `deposition_pool` (column 1 volume), all under
`geology.`. Before a successful fixture, numeric results are zero. These
session-only diagnostics are not saved and remain independent of world switches.
Run `bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_deposition`
to execute `tests/scenes/volcano_deposition.dsl` and retain its log and trace.

Historical sequences (H1) can be inspected with `geology find`, followed by
`geology history` (default 4-block cells) or `geology history 2|4|8`. The command
requires the same current planet/seed as the preceding find. It samples initial
terrain, runs three finite central eruptions with cold deposits retained as the
next eruption's substrate, and writes `volcano-history.csv` in the run directory.
The CSV contains event, tangent-plane x/y, initial ground, cumulative depth,
flow-event bitmask and rock. No world edits or runtime lava are created, and the
diagnostic works while geological activity is disabled.

Queryable fields are `geology.history_ready`, `history_supplied`,
`history_remaining`, `history_flank`, `history_foot`, `history_boundary`,
`history_radius`, `history_volume_error`, `history_energy_error`, and
`history_terminal_cooling` (all under the `geology.` prefix). Flank means radius
greater than 1.5 crater radii; foot means greater than 0.75 mountain radii. They
overlap and must not be summed. Radius ignores deposits thinner than 0.01 block.
Remaining volume is rejected source inventory, not discarded material. Terminal
cooling is explicit historical quiet-time heat removal, included in the ledger.
Results describe the last successful command, not live updates after moving.

Run `bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_history` for
the actual-terrain ledger route, then
`uv run scripts/plot_volcano_history.py <run-dir>/volcano-history.csv --output /tmp/history.png`
to plot the measured eruption stages. This is a data diagnostic; it does not
claim that historical deposits have already been integrated into world generation.

V11 world generation uses a separate immutable history cache on dry planets.
`geology find history` chooses the nearest non-overlapping selected history domain;
`geology find history face N` restricts that search to one cube face for boundary
and polar camera checks. `geology locate FACE U V` addresses an exact fixture and
reports an error when that address has no natural volcanic definition.
`geology find history edge` selects a selected historical domain whose radius
reaches a cube-face seam; `geology find history polar` selects one near a pole.
The resulting `geology.terrain_edge_distance` and
`geology.terrain_abs_latitude` fields expose the measured geometric margins for
assertions and screenshot reports.
During active simulation, `geology.heat_exposure`, `geology.heat_contact`,
`geology.heat_sources`, `geology.heat_blocked_sources`, and `geology.heat_damage`
expose the player's fixed-step lava hazard state. Damage is
gated by the weather-damage setting; the query itself remains read-only.
ordinary `geology find` still searches all natural mountains. After finding,
`geology history world` inspects the actual cached world result, without exporting
or importing a diagnostic snapshot. It prints `generation`, `depth`, `material`,
`fit_attempts` (up to four bounded cooling fits), `represented`, `quantization_loss`,
`rejected`, `retained`, `remaining`, and cache hits/builds/evictions/memory/CPU time.
Typed fields are `geology.history_world_ready`, `history_world_depth`,
`history_represented`, `history_quantization_loss`, and `history_rejected`, each
with the `geology.` prefix. Re-run the command after loading or changing bodies.

Fractional depths are rounded down in the stable tangent-plane grid, with the
lost representation reported separately from the conservative simulation ledger.
A domain still touching its closed border after fitting is rejected as a whole,
with a separate rejected volume; it never creates an artificial rim in the world.
The generator leaves existing terrain beneath added rock intact. The generation
band now reaches Y=383; the initial relief limit remains 240 and three historical
layers are bounded to 96 additional blocks. Atmospheric reference height is unchanged.
Neither the cache nor these diagnostics consume current eruption inventories.

`bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_history_world`
checks real rock/collision while activity is disabled, save/load, and a second
process that reconstructs the same deposits. Screenshots and both process logs
remain in the reported temporary directory.

`geology enabled on|off` persists the independent activity setting (default on)
in settings format V4 as `geology_enabled=1|0`. It also works before `start`.
The pause menu exposes the same setting as **Volcanoes** (System tab in tiny
windows). A failed DSL settings write fails the command without changing the
live setting. World save/load does not override this application setting.

When off, natural discovery, vent events, lava flow/cooling/water reactions and
ash falling/erosion stop. Inventories, heat and fractional simulation clocks are
retained; overlays remain visible, collidable and collectible. Re-enabling resumes
without catching up elapsed time. This does not pause ordinary water, weather,
fire or ecology. `weather damage` has no control over geology.
`geology step` explicitly becomes a no-op while disabled; its reply includes
`enabled=0`. `force`, `stop` and `deposit` fail while disabled, while inspect,
vents, inventory and typed queries remain available. `geology.active` continues
to describe the last admission, not whether simulation is enabled.

`tests/scenes/volcano_enabled.dsl` covers freeze/resume, saved fractional time,
heat, ash collision and world reload. Its harness also starts a second process
to check persisted settings. `volcano_disabled_force.dsl` expects a rejected
forced eruption. To capture both toggle states across menu layouts, run
`VOLCANO_TEST_RESOLUTION=480x320 bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_menu`
(also checked at 960x640 and 960x720).

`force` uses the canonical column 24 blocks east of the player, at procedural
surface height + 1. That column and its supporting block must be loaded and the
underlying vent cell must be air. It creates or reuses the stable vent at that address and
starts `unrest`; an already running event is rejected. `INTENSITY` is (0,1] and
`TICKS` is 1–36,000 eruption-phase ticks, excluding the prelude. An intensity of
1 has a 60-tick prelude; lower intensities take up to 180 ticks. Each tick is
0.5 active simulation seconds. `stop` accepts the 16-digit hexadecimal string
ID and enters cooling, retaining identity and event history. A stopped or
finished event can be started again after it reaches recovery.

`step` accepts 1–100,000 geology ticks, does not advance world time, and works
while paused. It only advances admitted, loaded vents within the active radius;
it never catches up parked vents. There are at most two active and 64 retained
vent records. Admission uses a 160-block radius and existing activity remains
until 224 blocks, measured along the surface plus height difference. Unloaded,
Nether/space and other-body vents are parked. A blocked outlet retains its
inventory while previously emitted lava can still cool. Inspect/vents/typed reads
do not discover or advance anything. Runtime discovery checks eligible dry
planetary volcanic peaks every two active seconds; Homeworld is debug-only.

The current world save V32 retains versioned `VOLCANO1`, `LAVA0003`, `ASH00002`
and `INVFR001` payloads with explicit little-endian scalar encoding, event state,
material markers, ash erosion credits, collection counters, six inventory
remainders and fractional step remainder. Old subsystem decoders remain covered
by unit fixtures, but V31 and older world files are not accepted by the game.

| Field | Type | Meaning |
| --- | --- | --- |
| `geology.enabled` | bool | Persisted activity setting; available before starting a world |
| `geology.lava_accumulator`, `geology.vent_accumulator` | number | Saved fractional seconds for the 10 Hz driver / nearest vent's 2 Hz step |
| `geology.present`, `geology.active` | bool | Nearest current-body vent exists / was admitted on the latest geology update |
| `geology.id` | string | Stable 16-digit hexadecimal vent ID, or all zeroes |
| `geology.position` | vec3 | Nearest vent's canonical map X/Z and world Y |
| `geology.phase` | string | `none`, `dormant`, `unrest`, `erupting`, `waning`, `cooling`, or `recovery` |
| `geology.event`, `geology.ticks` | number | Event sequence and cumulative active ticks for that vent |
| `geology.pressure`, `geology.reservoir` | number | Normalized pressure and remaining magma inventory in block units |
| `geology.records`, `geology.active_count` | number | Retained records and admitted vents across runtime |
| `geology.rejected` | number | Admissions rejected at the storage cap |
| `geology.lava_cells`, `geology.hot_cells` | number | Retained lava records and current hot cells |
| `geology.lava_volume`, `geology.liquid_volume`, `geology.solid_volume` | number | Total, liquid and solid partial/full block volume |
| `geology.supplied`, `geology.solidified` | number | Emitted and full-cell solidified volume |
| `geology.volume_error`, `geology.energy_error` | number | Conservation residuals; should remain near zero |
| `geology.evaporated_units`, `geology.reservoir_units`, `geology.water_energy` | number | Committed water parcels, external reservoir supply and lava heat spent |
| `geology.evaporated_water` | number | Committed water vaporization in block units (255 parcels per block) |
| `geology.cell_contact_credit`, `geology.cell_steam` | number | Unsatisfied face credit and bounded recent steam visual strength |
| `geology.lava_ticks`, `geology.blocked_transfers`, `geology.rejected_cells` | number | Fixed-step and bounded-flow diagnostics |
| `geology.cell_volume`, `geology.cell_liquid`, `geology.cell_temperature` | number | Lava overlay at the player cell |
| `geology.cell_collision_height` | number | Actual solid height used by collision, including ash |
| `geology.ash_cells`, `geology.ash_ticks` | number | Retained ash cells and fixed 10 Hz steps |
| `geology.ash_volume`, `geology.ash_supplied`, `geology.ash_washed` | number | Remaining, supplied and rain-exported ash in block units |
| `geology.ash_volume_error` | number | Supplied minus remaining minus washed minus collected; must be zero |
| `geology.ash_collected`, `geology.collected` | number | Ash / cold lava-overlay volume exported through collection, in block units |
| `geology.inventory_MATERIAL`, `geology.remainder_MATERIAL` | number | Whole blocks and remainder units (0–1023); MATERIAL is `ash`, `basalt`, `obsidian`, `scoria`, `pumice`, or `rhyolite` |
| `geology.cell_ash_height` | number | Ash volume / 1024 at the player cell, zero when absent |
| `geology.cell_silica`, `geology.cell_vesicles`, `geology.cell_quenched` | number | Overlay material marker fractions in [0,1] |
| `geology.cell_rock` | string | Predicted overlay product, final solid block name (`basalt`, `rhyolite`, `obsidian`, `scoria`, `pumice`), or `none` |

`deposit` supplies explicit debug material through the ordinary bounded deposit path.
X/Y/Z are integer local world coordinates, UNITS is 1–1024 (1024 = one block).
It reports requested/accepted units, can partially fill a cell, and aborts the
DSL command if nothing is accepted. Debug supply is counted in runtime ledgers but is not debited from a
vent. Lava requires a loaded cell inside an admitted vent domain; create and stop
a forced vent first when testing recipes. Ash only requires the loaded observer
neighborhood. Solid blocks, water and the other overlay reject deposition.

`geology inventory MATERIAL BLOCKS` sets the whole-block inventory count for one
of the six collection materials (0–999), preserving its remainder. This is explicit
debug setup, useful for full-inventory tests, and does not change source ledgers.
Typed inventory fields are read-only and never move a deposit or grant items.

Ash fallout debits the vent reservoir after lava emission: at intensity 1 it requests
32 units per 0.5-second erupting tick (8 while waning). Deterministic targets span a
7×7 grid with weather wind drift. Fallout checks the 12 cells above the outlet,
then searches from outlet Y+12 down to Y−24 for known support. A roof or unknown
column blocks emission/deposition. Deposits stack and fall one voxel per 0.1-second
step when support disappears; height is volume/1024 for rendering, collision and rays.
At most 2048 ash records are retained. Beyond ±96 blocks from the observer, unloaded
cells and other bodies park. Full ash remains erodible overlay, not a base block.
Rain/drizzle exports up to 2 units per second from exposed top layers. Exposure uses
a bounded 12-cell canopy probe; roofs farther above are outside this approximation.
Washed sediment leaves this local model; mudflow, water transport of sediment and
fractional placement are not implemented. Ordinary edits cannot erase ash layers;
left-click collection uses the volume transaction described below.

Lava source composition is a deterministic archetype from the vent identity/seed;
forced legacy vents supply dense mafic material. The `silicic` debug recipe supplies
dense silica-rich melt, while `scoria` and `pumice` supply gas-rich mafic/silicic melt.
Markers mix and move proportionally with volume. Water-committed freezing adds a
bounded quench-history marker; a failed water commit adds nothing. This is a
homogeneous, fixed-density gameplay approximation: quench history survives reheating
and transport, with no bubble expansion, gas pressure or glass recrystallization.

| Composition / cooling | Product |
| --- | --- |
| Mafic, vesicle marker < 0.5 | Basalt |
| Silicic (silica marker ≥ 0.5), vesicles < 0.5, quenched < 0.25 | Rhyolite |
| Silicic, vesicles < 0.5, quenched ≥ 0.25 | Obsidian |
| Mafic, vesicles ≥ 0.5 | Scoria |
| Silicic, vesicles ≥ 0.5 | Pumice |

A full cell commits its selected rock when it reaches ambient temperature; partial
solid cells retain height and material. Product thresholds are gameplay rules,
not a mineral crystallization solver. Without debug supply, each vent obeys
`reservoir + cumulative lava supply + cumulative ash supply = 256` blocks.

Use `make test-volcano-e2e` for a real Wayland route that covers force, pause,
manual stepping, mid-eruption save/load, parking, resume, stop and a second
event, followed by a closed-basin cooling/solidification check and a separate
two-vent route that verifies parked lava does not block a loaded vent's recovery.
The water-contact route covers finite and enclosed pools, mid-reaction save/load,
unloading/return, steam output and final basalt. Another route checks `target.hit`
and `target.position` above and inside a cooled
partial deposit, including looking down at its actual top surface.
The ash route checks fallout inventory, thin-layer selection, rain, roof cover,
support removal, unload parking and save/load continuation. The material route
checks all five full-block products and water-quench save/load. Run an individual
route with `bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_ash_layers`.
It retains the
isolated runtime directories, replies, traces and screenshots. Every geology
tick executes five lava and ash steps; its weather sample time stays frozen during the
command. Water flow does not advance with `geology step`; use explicit `fluid step`
when testing transport. Unloaded contacts park without offline catch-up.
To compare saved water exactly, issue `pause on` before `load`, then use
`stream wait` before inspecting water or stepping reactions. Loading wakes
fluid neighbors. An unpaused world can move water during the wait.
Water and ordinary block writes cannot overwrite an ash/lava/partial-solid
overlay. Left-click collection removes an ash layer or an ambient-cooled rock
cell by its actual volume.
Full cooled rock becomes a normal block. Storage and domain limits are described
in [the geology implementation record](architecture/18-volcano-preview.md).

Left-click collection keeps separate remainders for all six materials: 1024
units become one usable inventory block. For example, collecting a 512-unit ash
layer gives zero blocks plus 50%; collecting another 512 gives one block and zero
remainder. One click removes the entire targeted overlay cell, up to 1024 units.
The selected hotbar label and successful collection notice show fractional progress.
Hot or partly liquid lava cannot be collected, even if its crust can be targeted.
At 999 whole blocks, collection fails without changing the source or remainder;
a remainder already held at that limit survives until inventory space opens.
Different materials never combine. Normal full base blocks keep the ordinary
collection/placement behavior, and inventory placement still requires a whole block.

Source removal, heat/volume export and inventory credit commit together on the
main thread. Removal rechecks the source volume and rock type. Collected ash
satisfies `supplied = volume + washed + collected`; lava collection uses its
existing `removed` and `exportedEnergy` counters. Full rock already exported to
base terrain remains in `solidified`, not counted twice as overlay collection.
Overlay removal adds no base-block undo record, immediately updates collision/rays,
and wakes adjacent water; unsupported ash above falls on the next geology step.
No terrain mesh rebuild is needed. For overlay collection the mouse lifecycle's
`set_block_frame` and `mesh_frame` both report the successful collection frame,
and `mesh_ready` is immediately true. These fields are zero on failed clicks.

`volcano_collection.dsl` verifies real left clicks, save/load between two half-block
collections, full-inventory refusal, falling ash after support mining, rain-reduced
collection and separate basalt/pumice remainders. `volcano_rejected_deposit.dsl`
expects exit code 3 and confirms that failed geology setup aborts the script.

Water contact checks six faces after lava flow. Side faces use their overlapping
height; vertical neighbors require the lower cell to be full. Each successful
1/255-block water parcel consumes 4096 normalized enthalpy units for heating
from 293 K and vaporization. Fractional face credits are saved but carry no heat:
energy stays in lava until water commits. There is no transported water temperature,
steam pressure or condensation. `energy_error` includes `water_energy` in its balance.
Steam follows committed vaporization, with at most 24 cells × four puffs; the
visual strength is transient and zero immediately after load. Inspect prints
water totals and the player's lava cell temperature, credit and steam strength.

For example, after starting a flat world and settling its stream:

```text
pause on
geology force eruption 1 120
let vent = geology.id
geology step 60
assert geology.phase == "erupting"
save
geology step 10
load
assert geology.id == vent && geology.ticks == 60
geology stop ${vent}
```

### Ships

```text
ship begin
ship enter
ship exit
ship loadout explorer|laden
ship cruise METRES_PER_SECOND
ship autopilot on|off
ship land on|off
ship brake
ship input FORWARD STRAFE VERTICAL FRAMES
ship exhaust DEMAND
ship dust
```

Use `ui key 0` to select the starter ship in the last hotbar slot. During gameplay, `ui key 1` through `ui key 9` select the other nine slots in order. Aim at a clear spot and use `mouse right` to deploy, then aim at the hull and repeat to board. `target.block` reports `Spaceship`. See the [forest departure](visual/planet-deploy.dsl) and [polar lake](visual/planet-ice-port.dsl).

In the [Homeworld transfer replay](visual/planet-transfer.dsl), `ui key e` uses the same input as the pilot. In space near Earth it starts orbital alignment. `ui key e` or `ui key escape` during alignment finishes it. Both paths return control at 396 km with zero relative velocity above the original map coordinates. Wait for `world.dimension == "home"` and check `ship.driving` before applying thrust. The 400 km launch and the 396 km return use different thresholds to avoid repeated switches. The ship panel and `ship.speed` use the active frame's units.

On the surface, `ship exit` tries the same exit as the E key. It cannot initiate a world transfer. It replies `ok` or `blocked`. A blocked exit retains control so scripts can test `ship.driving` and make another attempt. The ship needs to be nearly stationary, within 1.5 metres of a supported surface and beside a clear exit path. The [docking replay](visual/planet-docking.dsl) saves and loads both a parked hull and a piloted craft.

Use `ship loadout laden` to test 36 tonnes of extra payload on the existing
explorer hull. The main thrust and collision geometry stay the same. Lateral
thrust is limited to 40% of the main thrust. `look` still turns the view
immediately. Check `player.velocity` to see how quickly the flight path turns.
At 60 m/s the predicted stop grows from 37.5 m to 150 m. The waypoint,
approach warnings and automatic pilot use the selected braking curve. The
64 m approach scan can only warn about hazards within its range.

Switch while piloting on spherical Homeworld with the ship stopped, cruise
off, no active braking and no pending `ship input`. Otherwise the command
reports `loadout_unavailable` while driving. `ship loadout explorer` restores
the default. Disembarking, changing flight frames, resetting or loading also
restores the explorer. A save taken while laden resumes under braking and
clears cruise. The [loadout replay](visual/planet-loadout.dsl) repeats the
same controls from one save and compares acceleration, turning and actual
braking travel before flying back to the missed pin.

The [laden landing replay](visual/planet-landassist-laden.dsl) repeats the island descent with `ship loadout laden`. Compare it with the [standard landing](visual/planet-landassist.dsl) at the same site. Both runs check that cancelling leaves enough height to stop and that the pilot can disembark after a single touchdown.

On spherical Homeworld select a map marker and press G or issue `ship autopilot on` while piloting. A pin within 5 m, an antipodal pin, missing fuel or no valid target gives `autopilot_unavailable`. The ship brakes any incoming drift, climbs if needed, follows the short great-circle route and stops within 5 m of the pin on the map. It stays aloft until the pilot chooses where to land. Route samples allow 96 m above the sampled sky and detached rock ceilings. Actual hull sweeps still stop at obstacles, and thrust uses cruise fuel. A long route can exhaust the tank.

Press Tab to release the pointer. Pilot shortcuts including E and mouse steering are ignored until Tab recaptures it. Press G again or issue `ship autopilot off` to disengage and brake. Left Shift or `ship brake` also brakes. WASD, Space, left Ctrl, mouse steering and X release control immediately. A new manual cruise replaces the automatic route. Changing or removing the target makes the ship brake. Loading a save taken under automatic control also begins braking. See the [waypoint flight replay](visual/planet-autopilot.dsl).

Use `ui key x` to toggle manual cruise or cancel automatic flight. One press
during assisted landing cancels the descent and brakes. Starting manual
cruise takes another press. `ui key f` toggles flight assist and
`ui key left_shift` requests braking. These shortcuts apply once per rendered
frame, including frames without a physics step. Use `ship input` for sustained
thrust during scripted flight.

For [assisted landing on the floating island](visual/planet-landassist.dsl), stop
waypoint flight and hover within 64 m of the chosen spot. Press U with the
pointer captured or issue `ship land on`. A controlled vertical descent can
also be taken over if enough height remains to brake. Drift, ascent, excessive
descent speed, missing fuel, an active waypoint flight or an unsuitable site
give `landing_unavailable`. The ship stays directly above the selected spot.
The entire hull needs level, dry support with room for the pilot to step out.
Water or lava in the descent path also blocks assistance.

The drive uses cruise fuel and checks clearance, support, exit and braking
distance each tick. It slows for the last 2 m and settles at 0.3 m/s. The
pilot stays aboard until E or `ship exit` after touchdown. Press U again,
use `ship land off`, X, Left Shift, `ship brake` or steer with the mouse to
cancel and brake. WASD, Space and left Ctrl take over thrust. A manual cruise
replaces assistance. A changed landing height, lost support, missing terrain,
insufficient fuel or loading a save cancels assistance and requests braking.
Hull contact and terrain waits still use the ordinary flight collision solver.

On spherical Homeworld while driving, `ship cruise` accepts 0 to 3200 m/s with fuel. Use `ship cruise 0` and vertical input to fly radially. `ship brake` cancels cruise and pending scripted thrust. Wait for `!ship.braking && ship.speed == 0` before measuring travel. An unavailable drive returns `surface_drive_unavailable`. See the [arch crossing](visual/planet-cruise.dsl).

The [shelf approach](visual/planet-approach.dsl) checks the ship's `GAP` against
the solid beneath the full hull, including elevated shelves and player edits.
`ALT` remains altitude above sea level. The extra panel appears near the ground,
when terrain is pending or when an obstacle lies on the current path. The path
scan covers stopping distance plus 1.5 seconds of travel, capped at 64 m. A
vertical descent reuses the full 64 m down scan. High speeds can require more
braking distance than this short-range instrument can see. Use Left Shift to
brake. The warning never applies thrust. `E` and `ship exit` check the landing
again before disembarking.

The [waypoint approach](visual/planet-guidance.dsl) selects a map marker, flies
toward it and tests the braking cue before crossing it. The surface HUD uses
the same `ship.nav.*` values. Its heading is zero facing geographic north.
Range and closing speed refer to the track on the reference sphere, so a
vertical climb alone gives no ETA. At the marker or its antipode there is no
unique bearing. Inactive guidance returns false flags and zero numbers.

Ship input components are in `[-1,1]` for 1-600 frames; exhaust demand is
0-1. `ship begin` starts a debug flight, while `ship enter` enters a local
recorded ship. Successful commands reply with `ship begin ok position=...`,
`ship enter ok block=...`, `ship input ok ... frames=...`,
`ship exhaust ok demand=...`, or `ship dust ok`. Invalid state replies identify
`not_playing`, `not_driving`, `no_recorded_ship`, `ship_not_local`,
`ship_unavailable`, `ship_exhaust_invalid`, or `no_surface_ship` as
appropriate. Input, exhaust, and dust require the appropriate driving/surface
state. The typed fields `ship.driving` and `ship.mode` are available for DSL
assertions; the current exhaust demand and scripted input frame count are
available in the `status` reply as `ship_exhaust` and `ship_input_frames`.

### Map markers

```text
marker add X Z COLOR NAME
marker list
marker target ID|none
marker remove ID
```

Colors are `red`, `amber`, `green`, `cyan`, `blue`, and `magenta`. Coordinates
are bounded to +/-1,000,000 and marker names are limited to 63 bytes. Marker
commands require an active surface world.

### Inventory browser

The inventory browser is opened with `E` during normal play. It pauses player
motion, releases the cursor, and keeps the inventory ledger unchanged while
you reorder the browser or hotbar bindings. The UI has an all-items tab, an
owned-items tab (including fractional materials), paging, count sorting, and
drag-and-drop between the catalog and the ten hotbar slots. `E` or `Esc` closes
it. The debug command path is deterministic and can exercise the same state:

```text
inventory open
assert inventory.open
inventory owned
inventory sort
inventory page 0
inventory press grid 0
inventory release hotbar 0
assert inventory.hotbar.0 > 0
inventory close
```

Available typed fields are `inventory.open`, `inventory.page`,
`inventory.drag`, `inventory.types`, `inventory.item.N`, `inventory.hotbar.N`,
and `inventory.count.N`. Use a numeric suffix in expressions, for example
`let stock = inventory.count.145` for Scots Pine logs. A leading decimal such
as `.5` still denotes a number. `inventory open`, `inventory close`, `inventory all`,
`inventory owned`, `inventory sort`, and `inventory page N` are state commands;
`inventory press|release grid|hotbar N` sends a pointer edge to the UI.

### Evolution

```text
evolution inspect [RADIUS]
evolution focus [RADIUS]
evolution region
evolution bootstrap status
evolution advance DAYS
evolution atlas
evolution preview ground|flight|aquatic SEED LENGTH WIDTH APPENDAGES SILHOUETTE
evolution pose ACTION SPEED PHASE TURN
evolution pose live
evolution pose freeze
evolution scenario ENERGY HYDRATION FATIGUE STRESS FOOD WATER SHELTER STORM DANGER
evolution catalog
```

`evolution preview` opens the specimen lab with a fixed view and decimal seed.
The three proportions are integer percentages (50–180); `SILHOUETTE` is 0 or 1.
It changes only the lab specimen. For example, `evolution preview ground 123 100
100 100 0` followed by `screenshot` captures the crawler. Use `flight` and
`aquatic` with the same seed to compare plans, or a final `1` for a solid
silhouette. In the lab, Space toggles rotation and V toggles silhouette mode.

After opening `evolution preview`, `evolution pose` selects a reproducible,
frozen animation snapshot. `ACTION` is `idle`, `wander`, `seek_habitat`,
`forage`, `seek_food`, `drink`, `seek_water`, `rest`, `seek_shelter`, `flee`,
`hunt`, `scavenge`, `mate`, `nest`, `alert`, or `dead`. `SPEED` is 0–8 metres
per second, `PHASE` is a cycle in [0,1), and `TURN` is a normalized turn rate
in [-1,1]. These values affect only the lab specimen. The preview deliberately
allows combinations such as a stationary attack, without changing live animal
needs or AI. `hunt`, `scavenge`, and `mate` preview contact with a target.

```text
evolution preview ground 123 100 100 100 0
evolution pose forage 0 0.48 0
assert evolution.preview_action == "forage" && evolution.preview_frozen
screenshot
evolution pose flee 2 0.35 0.7
screenshot
evolution pose live
assert !evolution.preview_frozen
```

`evolution pose live` resumes the chosen action, speed and turn with smooth
phase progression. Reopening `evolution preview` resets it to idle. Typed
fields `evolution.preview_action` (string), `preview_speed`, `preview_phase`,
`preview_turn` (numbers) and `preview_frozen` (bool), all under `evolution.`,
describe the lab configuration. Run `make test-animal-pose-e2e` on Hyprland to
assert the command path and capture 39 ground/flight/aquatic poses, including
opposite walking phases, rest, feeding, vigilance, courtship, strikes and
death. The harness always retains its temporary screenshots and reply log.

`evolution pose freeze` pauses at the current pose without resetting its phase.
`evolution scenario` requires an open specimen preview. Its first eight values
are finite numbers in [0,1]; `DANGER` is an integer: 0 safe, 1 alert, 2 threatened.
It calls the same `FaunaBehaviorEvaluate` used by world animals, then freezes
the selected pose at phase 0.48. Use `evolution pose live` to play its animation.
Replies contain the selected action, utility score and all supplied conditions.
`evolution.scenario_valid`, `evolution.scenario_action` and
`evolution.scenario_utility` expose the decision for assertions. Reopening the
preview or selecting a different action clears the decision; freezing, resuming
or adjusting the same action's phase preserves it.

This is a single decision under fixed conditions, not a live-world simulation.
The fixture assumes a reachable better food/water/shelter location when its
local availability is below 0.2, uses full food/water dependence and activity,
starts from idle and disables random wandering. Danger is supplied directly;
the fixture does not test player-distance perception, pregnancy, target selection,
pathfinding or contact damage. Needs stay fixed during animation playback.

```text
evolution preview ground 123 100 100 100 0
# Hungry, with food locally available.
evolution scenario 0.1 1 0 0 1 1 1 0 0
assert evolution.scenario_valid && evolution.scenario_action == "forage"
# The same needs, now threatened: safety interrupts feeding.
evolution scenario 0.1 1 0 0 1 1 1 0 2
assert evolution.scenario_action == "flee"
evolution pose live
evolution pose freeze
screenshot
```

#### Interactive animal scenarios

From the project directory in Hyprland, run `make animal-scenarios`. The terminal
menu selects 12 fixed situations: calm, hunger with/without local food, thirst
with/without local water, fatigue, exposed/sheltered storm, alert while hungry,
danger while hungry, hunger/thirst competition, and danger while exhausted.
Each preset asserts the game's actual decision before playing it. Presets do
not inject the expected action. This lab isolates the base need/alert decision;
world target selection and evolution-specific overrides remain outside its scope.

| Menu input | Effect |
| --- | --- |
| `1`–`12` | Select conditions, assert the expected decision, play the result |
| `g`, `f`, `w` | Repeat the current conditions with ground, flight or aquatic anatomy |
| `p` | Pause/resume at the current pose |
| `[`, `]` | Set the phase 0.1 cycles backward/forward and freeze |
| `v`, `t` | Set display speed or turn; these do not change the decision inputs |
| `c` | Enter all nine scenario values, and inspect the computed action/score |
| `o` | Pose-only preview, including hunt/scavenge/mate/nest/dead; no trigger assertions |
| `r` | Reopen the fixed-seed specimen and repeat current conditions/pose |
| `s` | Save a PNG and its capture report |
| `a` | Assert/capture all presets for the current anatomy and check threat recovery |
| `i`, `h`, `q` | Show current configuration, show help, quit |

All runs use a separate `/tmp/voxelcraft-animal-scenarios-*` working directory
with an assets symlink. The directory is printed and retained on success or
failure. `replies.log` holds the complete game output; `replay.dsl` holds the
submitted commands. To replay a session in the same isolated directory:

```sh
cd /tmp/voxelcraft-animal-scenarios-REPLACE_ME
/absolute/path/to/cube/build/normal/voxelcraft --debug-script replay.dsl --debug-stdin
```

An interactive replay ends with its last submitted command and leaves the game
open. It reproduces inputs and frozen phases; time spent watching live playback
between menu commands is not recorded. The game output is continuously drained
while the terminal waits for input. EOF, Ctrl-C and `q` close the child process.

`make test-animal-scenarios-e2e` checks all 12 presets for all three anatomies,
threat recovery, playback advancement and exact pause preservation. It retains
36 fixed screenshots plus one pause screenshot. This checks decisions and the
rendering command path; screenshots still need visual review. The standalone
`make test-animal-scenarios-script` checks the subprocess protocol without a GPU.
Use `uv run --no-project --offline python scripts/animal_scenarios.py --help`
for options, including `--seed`, `--plan`, `--binary`, `--resolution`, `--list`
and `--check`.

`evolution advance` advances the simulation clock and begins bounded regional
catch-up. For large jumps, use `wait until !ecology.catchup_pending timeout 600`
before checking updated populations. Region inspection and the typed ecology
fields are read-only; they no longer advance the simulation implicitly.

Inspect/focus radii default to 24 and range from 1 to 256. `advance` accepts
0.25-4096 days. `region` and `evolution bootstrap status` report the current
ecology region; `atlas` toggles the biology atlas and `catalog` reports catalog
counts. The typed `evolution.*` fields above expose the same region snapshot for
assertions: `evolution.region_available` is false before play or outside a
surface, and the remaining fields return deterministic zero/false defaults
while it is unavailable.

## Reply protocol

Replies are newline-delimited text on the debug output stream:

* `DEBUG_SCRIPT loaded path=... batch=0|1` confirms a file was parsed.
* `DEBUG_SCRIPT complete source=stdin|PATH` confirms a non-exit block finished.
* `DEBUG_SCRIPT exit code=N` precedes process termination through `exit`.
* `DEBUG_SCRIPT error source=... line=L column=C code=NAME message=...` reports
  parse, type, assertion, timeout, or callback failures.
* `DEBUG_CONTROL ...` carries readiness and command-specific diagnostics.

The human-readable command reply is useful for logs, but assertions should use
typed runtime fields rather than parsing `status` text. A command failure is
reported both in its `DEBUG_CONTROL` line (when the command produces one) and
as a `DEBUG_SCRIPT error` callback failure. The same diagnostic is also written
to stderr.

## Complete example

The following script starts from the menu, waits for the world and local stream
to settle, checks streaming state, enables water geometry bounds, captures a
screenshot, and exits successfully. Save it as `/tmp/water-check.dsl`:

```sh
cat > /tmp/water-check.dsl <<'DSL'
# This file intentionally ends with exit, so it is a batch run.
let origin = [15, 110, -252]
assert game.screen == "start"
assert settings.autosave == false
start
wait until game.screen == "playing" timeout 7200
teleport ${origin.x} ${origin.y} ${origin.z} 3.141593 -0.25
stream wait 300
wait until stream.surface_ready timeout 600
assert stream.audit_complete
water debug on
assert render.water_debug
status
screenshot
repeat 2 {
  status
}
exit 0
DSL
build/normal/voxelcraft --debug-script /tmp/water-check.dsl
```

For interactive control, start with `--debug-script PATH --debug-stdin` and
omit the file's final `exit`. Send blocks after the `DEBUG_SCRIPT complete`
reply:

```text
assert game.screen == "playing"
assert water.eyes_submerged
exit 0
```

## Troubleshooting

* No window or no `DEBUG_CONTROL ready`: verify an active Hyprland session,
  `WAYLAND_DISPLAY`, `XDG_RUNTIME_DIR`, and the socket path. This implementation
  does not fall back to X11/Xvfb.
* `DEBUG_SCRIPT loaded ... batch=1` but stdin is silent: the script ends in
  `exit`, so stdin handoff is intentionally disabled.
* `code=undefined`: check the exact runtime name or define a `let` first.
* `code=type`: check boolean requirements for `assert`/`wait`, numeric timeout
  and repeat values, and vector field access.
* For `code=assertion` or a `wait until` timeout, read `condition=` in the error message. A top-level comparison also reports `left=` and `right=` from the failing evaluation. For example, `assert game.screen == "playing"` on the start screen reports `left="start" right="playing" condition=game.screen == "playing"`. A compound condition such as `a && b` prints only the condition because the second branch may have been skipped. Long strings and conditions can be truncated to fit the 255-byte message.
* `stream wait result=timeout`: increase the frame budget (maximum 3,600),
  confirm the player is in a surface world, and inspect the reported pending
  section count. A timeout aborts the current block.
* `command rejected: not_playing` or `not_in_surface_world`: issue `start` and
  wait for `game.screen == "playing"` before the command; surface-only commands
  cannot run in space or from the menu.
* `command rejected: stream_operation_in_progress`: a `stream audit` or
  `stream wait` was issued while another one, or a `stream profile` sample, still
  owns the streaming pipeline. Wait for the running operation to reply, or for
  `stream.audit_complete` to become true, before starting another.
* `DEBUG_CONTROL cell inspect error reason=invalid_address`: the parsed address is
  in range but the active body or world state rejects it; check that the address
  form is correct for the current surface world.
* `DEBUG_CONTROL stream profile error reason=stream_profile_unavailable`: a
  sample is already running, a report already exists for this process, or the
  process was started with `--perf`. Run each sample in a fresh process.
* `unknown debug command`: either the name is misspelled, or a numeric argument
  is outside the range the parser accepts. The parser deliberately rejects
  out-of-range arguments instead of forwarding them, so a bad `cell inspect
  address FACE U V RADIAL` (face `0`-`5`, U/V `0`-`262143`) and a bad `block set`
  coordinate both surface here rather than as a runtime error.
* `use the DSL exit statement instead of quit`: replace `quit` with `exit N`.
* `code=syntax` at EOF or a brace: send the complete `repeat` block, including
  its closing `}`, in one stdin sequence. Keep `exit` last at top level.

## Surface contract boundary

`stream.cube.*` is a backend-specific diagnostic surface. It is intentionally
allowed to inspect cube coverage internals, but it is not a routing API for
gameplay or presentation. Runtime behavior should query the active
`SurfaceContract` capability (`physical coverage`, `physical raycast`, or
`physical pose`) and use the contract's opaque chunk handle when it needs a
backend-independent identity.

### Cube vertical geometry replay

`make test-cube-vertical-geometry-e2e` runs
`tests/scenes/cube_vertical_geometry_replay.dsl` under Hyprland. The scene
places the same flat 5x5 stone wall in legacy and cube worlds, captures both at
camera `0.000000,10.550000,0.000000`, and verifies cube activation. The exact
per-vertex transform invariant lives in `test_cube_generation`; the scene keeps
the real mesh upload and render path deterministic for visual review.
