# Voxelcraft

A Minecraft-style voxel sandbox built with raylib. Procedural chunks stream
around the player on spherical surfaces, with block edits
preserved in world saves. Chunks are rendered as cached visible-face meshes and
rebuilt when terrain changes or a new detail level is needed. Block textures are generated at
startup as a small pixel-art atlas.

## Current status

Current work, open blockers, and the activation target: see [STATUS.md](STATUS.md).

## Features

- Procedural world with five biomes: plains, forest, desert, snow, and
  mountains, each with its own surface blocks, tree density, and height profile
- Cube-native Homeworld trees generate deterministic roots, taxon-selected
  shapes and cross-face crowns before CGA, then render through the wind-aware
  flora mesh path
- Distant ridges and water follow Homeworld terrain beyond the streamed chunks.
  See the [Pine Bay comparison](docs/visual/pine-bay-horizon.jpg) for clear and rainy views.
- Caves and ore veins (coal, copper, iron, gold, diamond) underground, plus a
  bedrock floor; desert cacti and frozen ponds in low snow valleys
- Day/night cycle (4-minute loop) with animated sky, sun, moon, stars, clouds,
  and world lighting; pause it anytime with `F6`
- Unified environment presentation across Homeworld, planet surfaces, space,
  and the Nether: natural exposure and color response, weather-aware distance
  fog, wet surfaces, wind-driven reflective water, cloud cover, lightning,
  and scene-specific atmosphere; unsupported shader paths fall back safely
- Low/medium/high graphics quality presets control shadow resources, cloud
  range, and precipitation density. Medium is the default 1080p/60 FPS target
- Water blocks with translucent rendering and simple swimming physics
- Persistent volcanoes with fixed vents, finite lava inventory, local flow,
  cooling, water-contact reactions, ash layers, material-dependent cooling
  products, fractional collection, save/load and a `geology` debug DSL.
  Player heat exposure and a damage metric accumulate but do not yet reduce
  health; animal heat hazards and ecological restoration remain future work. See
  [the implementation boundary](docs/architecture/18-volcano-preview.md).
- Natural geology includes layered granite, limestone, shale, marble,
  chalk and gneiss; loam, podzol, silt and laterite vary soils and seabeds,
  while scoria, regolith, salt crust and new metal ores distinguish planets;
  peat, permafrost, rock salt, volcanic ash, pumice, sulfur, packed ice and
  quartz join the existing gravel, clay, mud, mossy stone, red sand, basalt,
  copper and crystal. The materials form deterministic deposits across
  seabeds, wetlands, mountains, deserts and planet-specific terrain; mine
  them or grab any visible block with middle-click
- Ecological terrain uses dedicated blocks instead of generic colors: homeworld
  plains, forests, and wet lowlands grow tall grass, ferns, moss carpets, and
  reeds; planetary biomass adds lichen, microbial mats, mycelium, crystal
  blooms, living canopies, luminous pods, spore caps, vent chimneys, and
  chemosynthetic mats. Ground cover is non-colliding, while stems and large
  structures remain solid and participate in flora wind/deformation rendering
- Homeworld ground details come from [editable Blender models](assets/models/homeworld/nature.blend).
  The shipped GLB is ready to use. Rebuild both files with
  `blender --background --factory-startup --python-exit-code 1 --python assets/models/homeworld/build_nature.py`
  and verify with `python3 assets/models/homeworld/check_nature.py`.
- Homeworld cliffs can host a [windmill](docs/visual/pine-bay-windmill.jpg).
  Edit [the Blender scene](assets/models/homeworld/windmill.blend) or regenerate it and the runtime GLB with
  `blender --background --factory-startup --python-exit-code 1 --python assets/models/homeworld/build_windmill.py`.
  Run `make test-one TEST=test_windmill` and `python3 tests/test_windmill_e2e.py` to check both parts and their motion.
- Torch block with dynamic point lighting: place torches and nearby block
  faces brighten in a radius, effective at night and underground
- Particle effects on block break/place
- Layered environmental audio crossfades between rain, wind, forest, water,
  caves, the Nether, and ship interiors. Three compact CC0 recordings are
  distributed with source/license records in `assets/LICENSES.md`; all other
  effects and missing-asset fallbacks are synthesized at startup
- Weather system: clear / rain / snow cycles; snow favors cold biomes and
  high altitudes; sky and clouds darken when stormy
- Auto-save every 60 seconds (toggle with `F8`)
- Undo/redo your edits with `Ctrl+Z` / `Ctrl+Y`
- Photo album (`P`): import images from any folder with live preview, browse
  them in a paged grid (arrow keys / wheel / page buttons), remove with
  `Delete`, or press `Space` to paint the selected image into the world as
  colored blocks. The album is also a placeable block: pick it up with
  middle-click, place it like any block, and right-click the placed album
  to open it. Album contents are saved with the world
- New blocks: stone slab (walkable half-height) and wooden doors (right-click
  to open/close)
- World structures: pine trees in snow biomes, a canyon system carved into the
  terrain with water at the bottom, and small wooden village houses
- Terrain generation and chunk mesh building run in the background, while space
  chunks use a 16-job worker queue that prioritizes the chunks nearest the
  player. Meshes are uploaded on the main thread so new areas stream in smoothly
  instead of hitching
- Binary save format V30 persists canonical surface pose, complete cell edits, the world seed, inventory, ship fuel and
  locator, active dimension, planet-world context, entities, ecology state,
  the evolution catalog, weather impacts, radiation and hydrology runtime
  state, the homeworld daylight clock, volcano/lava/ash state, fractional material
  inventory, player-authored map markers and navigation target, and stable
  cube-sphere addresses for the player and every surface edit.
  Only V30 world saves are accepted; V29 and older require a new world.
  The header records independent Homeworld and planetary topology versions.
  Homeworld uses cube-grid/1 and planets use legacy-map/1. Loading rejects a
  V30 header that specifies legacy-map for Homeworld. Fresh worlds and
  debug travel use the installed policy without an activation switch.
  The regional ecology payload has its own version (V7)
  and retains evicted regional history as well as cached records.
  New worlds use terrain generation version 11, which layers historical
  volcanic terrain over the version 7 drainage/lake/deposit base and version 8
  river terraces. Version 7 retains its original drainage, lakes and deposits;
  version 6 retains its earlier generation path. Versions 2–5 use the existing
  version 6 generation path. These generator versions are independent of save
  compatibility: old-format files are never migrated. Cube-grid keeps its own
  nominal generation version 9. See the
  [activation contract](docs/cube-contract.md).
  Rejected loads leave the file and live game intact; no files are deleted
- Image imports use a 256-color block palette for better color matching. Block
  edits are indexed for fast repeated imports and large builds
- Automatic save on quit (plus manual `F5` save / `F9` load); every successful
  save is written through a temporary file and atomic replacement, and keeps a
  synced backup of the previous file as `voxelcraft_save.bak`. Failed saves
  leave the existing main file unchanged
- The start page accepts a deterministic world seed (or generates one at
  random); starting again after returning to the menu creates a clean world
- `F4` switches to a third-person view (camera pulls back, walls occlude);
  `F10` saves a timestamped PNG and same-name debug report under `screenshots/`;
  the pause menu
  selects graphics quality, controls
  master/environment/music volume separately, and can return to the main menu.
  Preferences are atomically saved in `voxelcraft_settings.cfg`, separately
  from the world save
- Every generated solid planet is a world: space uses a spherical proxy, while
  landing streams a deterministic spherical chunk surface with
  planet-specific terrain, materials, sky colors, caves, liquids, and landmarks.
  Gas giants have deep atmospheres and gravity but no fake solid landing surface
- Minecraft-style content: stairs, fences, fence gates, glass panes, lava
  (swimmable, glowing), flowers and mushrooms on the surface, bookshelves,
  hay bales, pumpkins; 3D noise caves with water pools, abandoned mineshafts
  with timber supports, stone-brick dungeons, desert temples
- The Nether: build an obsidian frame with a nether portal inside and
  right-click it to travel to a red-lit underworld of netherrack, soul sand,
  lava lakes and glowing glowstone; portal back to return. Nether edits save
- Animals (cows, sheep, pigs, chickens) roam the daytime world; zombies and
  skeletons hunt you at night (zombies burn in sunlight). Left-click to
  defeat them
- Regional ecology tracks conserved nutrient pools, population migration and
  gene flow, and deterministic species branches. Active births and deaths
  feed back into regional populations; passive spawns and offspring register
  in the Biology Atlas with stable surface and lineage identities
- Meteors streak across space skies
- Underwater tint when the camera is submerged (plus splash sound and bubbles
  while swimming), a soft procedural ambient music loop, and an `F3` debug HUD
  (position, FPS, chunk/mesh queues, particles, weather, time, ship speed)
- Space: fly above y=120 to leave the atmosphere - zero gravity (Space/Ctrl
  move up/down), a starfield, galaxy bands, named planetary systems,
  and drifting asteroids made of moon rock, meteorite and moon sand.
  Mine asteroids, build in zero-g, and take the blocks back to the surface.
  Space edits are saved with the world. The X/Z space is procedurally streamed
  without a gameplay boundary; chunks still generating do not block the ship
- A real starfield: every visible star is a deterministic, named system from
  the star map, with its own reachable coordinates and two to six planets;
  the same stars remain continuous from ground night skies into space
- Planets follow inclined Kepler-style orbits: each system has a distinct
  three-dimensional orbital plane with small planet-to-planet deviations;
  inner worlds move faster than outer worlds, and every planet rotates on its
  axis while orbiting its star
- A deterministic physical profile links each planet's orbit and host-star
  luminosity to temperature, then derives mass, surface gravity, atmosphere,
  ocean coverage, terrain roughness, rotation, rings, space appearance and
  surface generation from the same identity
- Stars are real places: glowing star-matter orbs (self-illuminated blocks)
  drift among the asteroids - land on them, mine them, bring the light home
- Spaceship block: place it (middle-click to select), right-click to climb
  in, then fly between stars at up to 30 blocks/s (W/S/A/D thrust, mouse
  steer, Space/Ctrl up/down). Approach a named planet and press E to land in
  its surface world; take off above the atmosphere to return to the same orbit
- Code is organized by ownership under `core`, `world`, `space`, `ecology`,
  `gameplay`, `presentation`, and `app`; large runtime, rendering, entity, and
  streaming implementations are split into focused translation units

## Architecture

Production code lives entirely in the seven directories under `src/`. Public
headers use module-qualified includes, while shared implementation details stay
in module-private `*_internal.h` and `*_dependencies.h` headers. Common data is
owned by `core/config.h`, the focused `world/` type headers (`block_type.h`,
`chunk_types.h`, `terrain_types.h`, …), `gameplay/player_types.h`, and
`gameplay/ui_types.h` instead of a global catch-all types header. Mutable chunk,
space, Nether, renderer, and entity state is not exported from public headers;
consumers use read-only views, snapshots, or explicit setters.

The component responsibilities, the dependency direction the architecture test
enforces, the per-frame execution order, and the thread ownership model are
described once in the [architecture overview](docs/architecture-overview.md).
The reasoning behind decisions that are expensive to reverse is recorded in the
[ADR set](docs/decisions/README.md).

Make remains the only build system. `mk/modules.mk` discovers production source
files per module, and `mk/components.mk` maps those sources to ownership
domains. The main build emits one object and dependency file per C source. Each
ownership domain is also linked as its own static archive, so the
final executable composes seven explicit component artifacts instead of
linking a flat object list. `tests/test_architecture.sh` enforces module placement, include
qualification, public-state boundaries, hotspot size limits, and the expected
facades.

Optional extensions use the same ownership rules through a small stable plugin
ABI in `src/core/plugin.h`. Shared objects are declared independently in
`plugins/manifest.mk`, built under `build/<variant>/plugins/`, and loaded in a
deterministic priority/id order with `--plugin-dir DIRECTORY`. A plugin only
receives lifecycle callbacks and an opaque host context, so work on world,
ecology, presentation, or tooling extensions can proceed in separate targets
without adding private cross-module includes to the game. The optional telemetry extension reads hydrology on the same surface face as the active simulation.
Plugins may also publish a versioned read-only service through the host
registry, allowing independent extensions to share narrow contracts without
introducing mutable cross-module globals. See [plugins/README.md](plugins/README.md)
for the ABI surface and the layout a new plugin has to match. Hydrology service ABI 2 gives telemetry the map coordinates of the active region’s center.

## Build

`make prerequisites` prints the install command for this machine, what it is
missing, and the optional tools each target needs. The dependency list itself
lives in `mk/deps.mk`; CI and this document are tested against it.

```sh
make
```

The executable is written to `build/normal/voxelcraft`; `make voxelcraft`
remains available as an explicit build target and `make run` builds and starts
that binary. Build and test artifacts stay under `build/` and are never written
into `src/` or `tests/`.

The first build downloads and compiles the vendored raylib (about 30 seconds).
That archive is the build's only external input and is checksummed; a build
root that already has it is not rebuilt.

### Variables that change the build

| Variable | Default | What it does |
| --- | --- | --- |
| `BUILD_ROOT` | `build` | Where all artifacts go. A second root is the only way to build without reusing the first one's objects. |
| `BUILD_VARIANT` | `normal` | Subdirectory for a flag set: `normal`, `sanitize`, `coverage`, `ci`. Variants do not share objects. |
| `RAYLIB_VERSION` | `6.0` | The vendored raylib tag. The sources target the 6.x API, so changing it is a real choice. |
| `RAYLIB_SHA256` | pinned digest | Verification of the raylib tarball. Empty skips the check for one build and says so. |
| `CC`, `CFLAGS`, `LDFLAGS` | see the `Makefile` | Standard overrides. These reach the game, never the vendored raylib, which builds with its own flags. |
| `TEST_TIMEOUT_SECONDS` | `120` | Per-binary timeout in `scripts/run-tests.sh`. |
| `TEST_ENTITY_ECOLOGY_TIMEOUT_SECONDS` | `900` | The one test with its own, longer budget. |
| `SANITIZER_LEAKS` | `1` | `0` disables leak detection under `test-sanitize`, for environments that run every process under `ptrace`. |
| `CLEAN_ROOT` | `build/clean-root` | Scratch build root used by `test-clean-root`, which builds and tests from empty. |
| `SKIP_DOCS_PROBE` | unset | `1` makes the pre-commit hook skip the runtime documentation probe. |
| `UV_CACHE_DIR` | uv's default | Must be writable for the `uv run --offline` targets; a read-only cache is a hard failure, not a fallback. |

`make test-clean-root` builds and runs the suite against an empty `BUILD_ROOT`.
It is slow by design: a warm build directory hides problems in the flags the
vendored raylib actually receives and in anything that only works because a
previous build left a file behind.

### Git hooks

`make hooks` links `tools/git-hooks/pre-commit` into `.git/hooks/`. The hook
runs `make check-docs` on every commit and, when the staged change touches
`src/`, `mk/` or the `Makefile`, `make docs-probe` as well (skipped outside a
Wayland session, or with `SKIP_DOCS_PROBE=1`). Nothing enforces that the hook
is installed; install it once per clone.

Build the built-in component archives and optional plugins as independent targets
(they can run concurrently with `make -j`):

```sh
make -j components plugins
build/normal/voxelcraft --plugin-dir build/normal/plugins
```

`make component-world` (or any other `component-*` target) emits only that
ownership domain's archive under `build/<variant>/modules/`. The component
manifest generates these targets and their archive rules, so adding a domain
does not require duplicating Makefile recipes. `make components` emits all
seven archives, and the executable links them as a linker group so cross-domain
calls resolve without exposing private headers. `make plugins` emits shared
objects under `build/<variant>/plugins/`.

`--plugin-dir` is optional; repeated, empty, or overlong values fail fast.
Without it, the game starts exactly as a plugin-free build.

### raylib is vendored

The project builds its own raylib and links it statically. Nothing about the
host decides which raylib the game uses:

- The pinned version lives in one place, `RAYLIB_VERSION` in the `Makefile`.
- The first build downloads that release, unpacks it under `build/raylib/`, and
  compiles it with **both** the X11 and Wayland GLFW backends. One library, one
  binary: GLFW picks the session type at startup, so X11 desktops and a
  Wayland-only Hyprland use the same `build/normal/voxelcraft`.
- A raylib installed elsewhere — a different major, a stale hand-built copy
  under `/usr/local`, or none at all — is irrelevant. It is not consulted and
  cannot be linked by accident.

This replaced a chain of increasingly fragile alternatives: reading the system
package through `pkg-config`, then a second "wayland" build variant, then a
compile-time version probe. Each one still left a way for the build to
disagree with itself, because the version genuinely in play was decided by the
machine. Vendoring removes the question instead of answering it at runtime.

Practical notes:

- To build offline, place the release tarball at
  `build/raylib/raylib-$(RAYLIB_VERSION).tar.gz`; the download is skipped. A
  hand-placed tarball is checksummed exactly like a downloaded one.
- The tarball is verified against `RAYLIB_SHA256` in the `Makefile`, because a
  tag can be moved and this archive is the build's only external input. A
  mismatch prints the measured digest; `make RAYLIB_SHA256= ...` builds once
  without the check.
- Building raylib needs the Wayland/X11/GL development packages, including the
  X11 extension headers GLFW's X11 backend includes. `make prerequisites`
  prints the install command for this machine and what it is missing; the list
  itself lives in `mk/deps.mk`, and both CI and this section are tested against
  it. Missing packages are named before compilation rather than surfacing as
  errors inside third-party code.
- `make clean` removes `build/` including the vendored raylib, so the next
  build re-downloads and recompiles it (about 30 seconds).
- Override the version only deliberately: `make RAYLIB_VERSION=6.2`. The
  sources target the 6.x API, so this is a real choice, not a compatibility
  switch.

## Test

```sh
make test
make test-one TEST=test_player_collision
make test-sanitize
make check-docs
# Focused input-log and cross-system deterministic replay checks:
make test-simulation-replay
# The probe driver's location guards (tools/probe/README.md):
make test-probe-tool
# Standing checks: one DSL parser (self-tested), and perf deltas judged against
# their spread (docs/performance-comparison.md)
make test-dsl-authority test-perf-compare
```

`make test` builds and runs every test binary with a per-test timeout and a
summary. For local iteration, `make test-one TEST=<name>` builds and runs only
that registered test. Use the complete manifest as the pre-merge/CI gate, not as
the default loop for every single-module change. `make test-sanitize` rebuilds
the same matrix under
`build/sanitize/` with AddressSanitizer and UndefinedBehaviorSanitizer, so it
cannot contaminate a later regular test run. Environments that run every
process under `ptrace` can use `make SANITIZER_LEAKS=0 test-sanitize`; CI keeps
leak detection enabled.

The real-game E2E routes use the debug stdin protocol in the active Hyprland
Wayland session. They use the session GPU and do not provide an Xvfb/software
rendering fallback:

```sh
make test-e2e
# Bounded graphics/debug route used by the optional Hyprland CI job:
make test-debug-graphics-e2e
# Focused diagnostics cache, world identity, plugin ABI and report checks:
make test-chunk-diagnostics-e2e
# Independent 600-frame polar route, also included in that CI job:
make test-polar-e2e
make test-cube-vertical-geometry-e2e
make test-cube-decorative-collision-e2e
make test-cube-v30-reload-e2e
make test-v30-cell-reload-e2e
```

The full route covers startup, materials and flora, weather and hazards,
fluid behavior, save/load, spherical seams and poles, debug reports, and
nonblank screenshots. It also runs the bounded route, which exercises
pause/map/camera/look/mouse/ship controls. `make test-coverage` produces XML
and HTML reports under `build/coverage/` when `gcovr` is installed. GitHub
Actions defines GCC, Clang, sanitizer, streaming performance, coverage, and
release-package jobs. Graphics CI requires a self-hosted `hyprland` runner and
`VOXELCRAFT_HYPRLAND_RUNNER=true`.

Implementation milestones and acceptance evidence are tracked separately in
the [architecture index](docs/architecture/README.md), and the rules those
documents follow are in [documentation rules](docs/documentation-rules.md). Roadmap stages marked
complete describe their bounded implementation scope: climate and hydrology
currently integrate one active 128x128 region, without global heat transport,
dynamic global river transport, ocean currents, or off-screen catchment
integration. Static terrain generation has a separate spherical drainage atlas. The
[verification record](docs/architecture/06-deterministic-replay-and-ci.md)
dates test results. The historical full E2E polar-input timeout was not reproduced
in the [2026-09-19 recheck](docs/architecture/15-polar-e2e-reliability.md), which
passed the full route and corrected stdin reply ordering. Historical suite passes
do not certify later changes.

The Linux release gate is `make release-check`. It builds a versioned archive
under `dist/` and writes a SHA-256 checksum beside it. Release archives do not
include user save files.

Run a deterministic performance route with `build/normal/voxelcraft --perf`. Use
`--perf-report PATH` to choose the key/value report and `--perf-baseline PATH`
to enforce the 5% CPU/GPU/upload and estimated live-mesh regression gates.
The route runs hidden by default. Reports record `window_mode`. The baseline
check rejects cross-mode comparisons, treating older unmarked reports as
visible. Use `--debug-visible` for deliberate foreground debugging.
Performance reports use schema v3; older baselines are rejected and must be
recaptured. Resource stability is measured after chunk generation, meshing, and
uploads settle. Mesh byte fields estimate public raylib `Mesh` buffers and are
not driver-reported VRAM.

`make -s benchmark-chunks` measures the mesh pipeline on its own; its dated
samples and the invariants that must not move live in
[terrain performance](docs/terrain-performance.md). The two routes answer
different questions and neither replaces the other.

Visual debugging uses a small scene DSL. Start the binary with one of these
debug entry points:

```sh
build/normal/voxelcraft --debug-stdin
build/normal/voxelcraft --debug-script PATH
build/normal/voxelcraft --debug-script=PATH
```

`--debug-stdin` accepts complete DSL blocks from standard input, while
`--debug-script` loads one file before the first frame. The two options can be
combined: the file runs first, then stdin blocks are accepted after the file
completes without `exit` or after a non-batch error stops its executor. A file
whose final top-level statement is `exit` owns the process and does not hand
off to stdin; success returns the requested code, while an earlier DSL failure
returns a nonzero code. A top-level `exit [CODE]` submitted through stdin also
ends the process. A hidden file-only run also exits when the script finishes.
Hidden stdin sessions exit at EOF. Invalid script options and unreadable files fail startup.
Both modes use a fixed 60 FPS debug clock and disable autosave.

DSL runs create a hidden, silent OpenGL window in the active Hyprland/Wayland
session. Use `--debug-visible` for manual interaction or `--debug-hidden` to
force background operation. Normal play remains visible. Ensure
`WAYLAND_DISPLAY` names a socket below `XDG_RUNTIME_DIR` before starting the
binary; the graphical E2E test uses the same session GPU. See the
[full Debug DSL reference](docs/debug-dsl.md) for the grammar, command
catalog, runtime fields, lifecycle details, and troubleshooting.

```text
let origin = [15, 110, -252]
start
wait until game.screen == "playing" timeout 7200
teleport ${origin.x} ${origin.y} ${origin.z} 3.141593 -0.25
stream wait 300
assert stream.surface_ready
repeat 2 {
  water debug on
  water debug off
}
exit 0
```

The DSL provides immutable `let` values, numbers, booleans, strings and
`[x,y,z]` or `vec3(x,y,z)` vectors; arithmetic, comparisons and boolean
expressions (`and`/`or`/`not` or `&&`/`||`/`!`); optional trailing semicolons;
`${expression}` command interpolation; `assert`; frame-based `wait until ...
timeout FRAMES`; finite `repeat`; and top-level `exit [CODE]`. It intentionally
has no `if`, `while`, or functions. The executor caps total statement steps and
expression depth so malformed automation cannot run without bound. Replies use
`DEBUG_SCRIPT` for scene lifecycle and `DEBUG_CONTROL` for command diagnostics.

Expressions can read `game.screen`, `world.seed`, `world.dimension`,
`player.position`, `player.velocity`, water submersion/surface fields,
`stream.surface_ready`, `stream.missing_surface_chunks`,
`stream.audit_complete`, fluid volume/surface/overflow fields, target hit/block
and position, ship driving/mode, water-render debug fields, and
`settings.autosave`. These are typed runtime values; assertions do not parse
the human-readable `status` reply.

Command statements retain the debugging actions: `start`, `screenshot`,
`status`, `stream audit [RADIUS]`, `stream audit at X Y Z [RADIUS]`,
`stream wait [FRAMES]`, `save`, `load`, `water debug [on|off]`,
`water debug through [on|off]`, `map`, `teleport X Y Z YAW PITCH`, look,
marker, player input, ship, view, fluid, and evolution commands. Movement
components are clamped to `[-1,1]`, scripted input lasts 1-600 frames, marker
names retain UTF-8 text, and marker colors are `red`, `amber`, `green`, `cyan`,
`blue`, or `magenta`. Screenshot replies contain both PNG and TXT report paths.
The debug interface is disabled during a normal launch.

Use `--debug-trace [PATH]` to continuously write a 10 Hz JSONL trace.
Without an explicit path, traces are written under `debug-traces/`. Samples
include player and camera motion, facing direction, environment state,
targeted blocks, current section model state, and chunk generation/mesh queue
metrics. Each record is flushed and write failures disable tracing after one
error. Chunk/section transitions and invisible targeted blocks trigger samples
without shifting the periodic deadline; debug actions are lightweight event
records. Records include Unix milliseconds and monotonic elapsed milliseconds;
samples also report the focus/target section pipeline stage, stage age, mesh
snapshot/current stamps, and solid/water/flora vertex counts. `stream audit`
runs incrementally, emits at most 16 issue details, and
marks results stale when chunks change during the scan.
For frame-by-frame capture, add `--debug-trace-frames`; it implies
`--debug-trace` and writes one sample after each playing frame. The per-frame
`render` object includes the measured Raylib frame interval, nonblocking GPU
world-pass query results (with the query's source frame), world candidate and
draw counters, effective render distance, and render dimensions.
`stream wait` keeps the simulation running until the 3x3x3 section region
around the command's starting position reaches the ready/implicit pipeline
stages. Global generation and mesh queue counts remain in the reply as
diagnostics but do not prevent local work from settling. Queued commands resume
after two ready frames or a timeout (300 frames by default, up to 3600).
`water debug` draws visible surface-water section bounds and reports their
triangle counts; `water debug through on` draws those bounds through terrain
for diagnosing hidden or overlapping water geometry.

V30 topology/save regression under Hyprland: `make test-surface-topology-e2e`; fresh cube reload: `make test-cube-v30-reload-e2e`; complete cell/undo reload: `make test-v30-cell-reload-e2e`.
It checks Homeworld, planetary and space round trips, rejected headers, and
transactional rollback in an isolated temporary directory.

## Run

```sh
make run
```

## Controls

- Start page: choose `Varied` or `Flat`, enter or randomize the world seed, then
  click `Start` or press `Enter`
- `WASD` move, `Shift` sprint, mouse look
- `Space` jump, or swim up while in water
- `F` toggle floating mode; in floating mode `Space` up, `Left Ctrl` down
- `Tab` release/capture the mouse; `M` opens the star map from Homeworld or space
- `L` toggles the main ship locator; local ships get a direction and distance,
  while ships in another world show their last parked location
- Left click: break the targeted block
- Right click: place the selected block (ghost preview shows the target cell)
- Middle click: select the targeted block type into the selected hotbar slot
- `E`: open the full inventory browser. Use the `All items`/`Owned` tabs,
  mouse wheel or page buttons to browse, drag a material onto another slot to
  reorder it, and drag it onto the hotbar to bind it. `Sort by count` groups
  stocked materials first; `E` or `Esc` closes the window.
- `K`: cycle the selected slot through Blue Brick, Blue Roof Tile, Red Lacquer
  Wood, White Plaster, Dressed Stone, and Wood Lattice. New worlds start with
  64 of each. These are full-block building materials; lattice has transparent
  openings but a full-block collision box. Roof tiles do not change stair shapes.
- Mouse wheel: cycle the hotbar selection
- Hotbar: `1` grass, `2` dirt, `3` stone, `4` wood, `5` plank,
  `6` sand, `7` snow, `8` glass, `9` water, `0` spaceship. Breaking blocks
  collects them and placing blocks consumes them
- `[` / `]` decrease/increase view distance; local terrain fades into fog at
  the configured square chunk boundary, so only the nearby grid remains clear
- `F6` toggle the day/night cycle
- `F7` cycle the weather manually
- `F8` toggle auto-save
- `F3` toggle the debug HUD
- `N` lock/unlock the targeted evolvable organism for scanning, `B` open/close
  the Biology Atlas
- `O` toggle nearby planetary orbit trajectories
- `F4` third-person view, `F10` debug screenshot (PNG plus a same-name
  `key=value` TXT report under `screenshots/`)
- Pause menu: low/medium/high graphics quality, master/environment/music
  volume, music on/off, save, and return to menu (`-`/`+` still adjust master)
- Fly above `y=120` to enter space; approach Homeworld and press `E` to return
- Spaceship: right-click a placed ship to enter, W/S/A/D + Space/Ctrl to fly,
  E to exit or land when a planet prompt is visible; rise above the planet's
  atmosphere to return to orbit. Press `R` while flying to restore the unlimited fuel tank
- Nether portal: obsidian frame + portal block, right-click to travel
- `Ctrl+Z` / `Ctrl+Y` undo / redo block edits
- `P` open the photo album (Enter add image, Space paint it into the world, Delete remove)
- Album block: middle-click a placed album to pick it up, place it like any
  block, right-click it to open the album
- Slab: place like any block, walk over it (half-height); middle-click to pick
- Door: place like any block, right-click to open/close
- `F5` save map to `voxelcraft_save.txt`; `F9` load map from it
- Flat mode: press `I`, enter or paste a local image path, use `Tab` to toggle
  grayscale relief or flat color mode, adjust precision from 16 upward with
  `[`/`]` or `-`/`+`, then press `Enter`
- `F1` toggle help
- `Esc` open the pause menu (Resume / Save World / Save & Quit); the world and
  day/night cycle freeze while paused

`make test-clean-root` builds in a fresh, private subdirectory of `CLEAN_ROOT`. Existing files in that directory are preserved.
