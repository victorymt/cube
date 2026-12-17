# Voxelcraft developer guide

Run commands from the repository root. Start with the [player guide](../README.md#run) to launch a world. For code changes, check the [component boundaries](architecture-overview.md) and the [project instructions](../AGENTS.md).

## Build options

Run `make prerequisites` to see missing tools and the install command for your machine. Package lists live in [mk/deps.mk](../mk/deps.mk). `make` builds the game. `make run` also starts it. To inspect command-line options without starting a window, run `build/normal/voxelcraft --help`.

The [Makefile](../Makefile) pins the raylib release and SHA-256 digest. [mk/raylib.mk](../mk/raylib.mk) verifies, patches and builds it with both GLFW display backends. The game links this static library even if a system copy is installed. See [ADR-001](decisions/ADR-001-vendored-raylib.md) for the rationale.

For offline builds, copy the release tarball to `<BUILD_ROOT>/raylib/raylib-<RAYLIB_VERSION>.tar.gz` before running `make`. The checksum applies to local copies too. **`make clean` removes the managed build root, including the archive.** Keep a copy elsewhere if you need to rebuild offline.

| Make variable | Default | Use |
| --- | --- | --- |
| `BUILD_ROOT` | `build` | Isolate the entire build, including raylib. |
| `BUILD_VARIANT` | `normal` | Separate game and test objects for `normal`, `ci`, `sanitize` and `coverage` builds. Variants under one root share raylib. |
| `RAYLIB_VERSION`, `RAYLIB_SHA256` | Pinned in the Makefile | Update together when changing the release. An empty digest disables verification for that build. |
| `CC`, `CFLAGS`, `LDFLAGS` | See Makefile | Select the compiler and flags for the project. The raylib sub-build uses its own flags. |
| `TEST_TIMEOUT_SECONDS`, `TEST_ENTITY_ECOLOGY_TIMEOUT_SECONDS` | `120`, `900` | Set the general per-binary timeout and the longer entity ecology timeout. |
| `SANITIZER_LEAKS` | `1` | Set to `0` for a local sanitizer run under `ptrace` if leak detection cannot run. |
| `CLEAN_ROOT` | `build/clean-root` | Parent of the temporary clean build. The target removes its own child directory and preserves existing files. |
| `UV_CACHE_DIR` | uv default | Select a writable cache for the offline animal scenarios. |

The build writes a SHA-256 fingerprint to `build/<variant>/far/sampler.h`. The [sampling sources](../mk/modules.mk) share a list with `test_terrain_cube`. Include new terrain generators in `TERRAIN_CUBE_SRC` or one of its source groups. The compiler tracks included headers. Run `make test-one TEST=test_far_cache` to check reuse and rejection of cached tiles across processes.

## Components and plugins

[Module discovery](../mk/modules.mk) and the [component manifest](../mk/components.mk) map sources to archives under `build/<variant>/modules/`. Use `make component-world` for one archive or `make components` for all of them. Include `voxelcraft` when you also need the executable.

```sh
make -j4 voxelcraft plugins
build/normal/voxelcraft --plugin-dir build/normal/plugins
```

Omit `--plugin-dir` to play without extensions. The [plugin guide](../plugins/README.md) covers the manifest, load order, lifecycle callbacks and versioned services. The [architecture tests](../tests/test_architecture.sh) check module placement, public headers and shared state.

## Choosing tests

Choose the smallest check that exercises the change. Add a focused regression test if the existing cases miss it. Test names come from [mk/tests.mk](../mk/tests.mk).

| Change or goal | Command |
| --- | --- |
| Documentation only | `make check-docs` and `make docs-probe` when runtime names or commands change |
| One module | `make test-one TEST=test_player_collision` with the relevant test name |
| Player-visible behavior | Add the matching [graphics route](#graphics-and-scene-replay) |
| Shared header, build graph, scheduling, save format or cross-module contract | `make test` |
| Before merging or releasing | `make test-clean-root` |
| Compiler checks, sanitizer suite and clean build together | `make test-ci` from a clean worktree |
| Address and undefined behavior sanitizers | `make test-sanitize` |
| Coverage | `make test-coverage` with `gcovr` for XML and HTML under `build/coverage/` |
| Cross-system deterministic replay | `make test-simulation-replay` |
| [Terrain sampling and previews](../tools/probe/README.md#landscape-survey-grids) | `./dev test survey` |
| Probe location, DSL parser and performance comparison tools | `make test-probe-tool test-dsl-authority test-perf-compare` |

`make release-check` cleans the build root, runs regular and sanitizer tests, rebuilds the Linux package and validates the archive and checksum. Find the versioned tarball and SHA-256 file under `dist/`. The package includes assets and the player README. Saves stay outside the archive.

## Developer CLI

Run `./dev --help` in the checkout with Python 3. `./dev doctor` checks the local build and Wayland session. Offline reports and DSL checks also work without a display. Run `python3 tests/test_dev.py` for the CLI tests.

```sh
./dev dsl check
./dev scene list volcano
./dev scene run volcano_menu --trace-frames
./dev scene view latest
./dev trace latest
./dev repro latest
```

The CLI keeps isolated runs in `.cubetest/runs` and prints each new HTML or ZIP path under `.cubetest/reports`. Set `CUBE_DEV_HOME` to relocate both. `latest` selects the most recently completed CLI run, including failed runs with a manifest. You can also supply an existing runner directory. `./dev scene diff DIR_A DIR_B` lets you choose captures from either run. Check the camera and renderer warnings before interpreting pixel differences. The trace viewer also accepts a JSONL path. The chart uses sample order and marks the nearest samples to captures. Look for GPU measurements only when fresh timing data exists.

Use `-o PATH` for a new output file. Reports embed screenshots, logs and samples, so large traces need more browser memory. The reproduction ZIP includes the executed scene, manifest, log, trace, performance report and captures when available. Review paths and content before sharing. Saves, settings and assets stay local. A replay that needs an existing save requires that fixture separately.

Run `./dev scene batch volcano_menu cube_selection_alignment --retries 1 -o batch.json` for serial, isolated attempts. The command exits nonzero if any scene still fails. `./dev scene batch --failed-from batch.json` selects the failed names and paths. Supply any desired run flags again. Each summary records its own options, attempt statuses and available run directories.

`./dev test survey` builds the normal modules, then runs the probe location checks, terrain preview tests and survey tests without a display. It uses Python 3.11 or newer and the standard library. For just the location checks, run `make test-probe-tool` after `make modules`.

`./dev test affected` prints suggested checks for changes since HEAD and untracked files in development directories. Use `--since REF` to change the base, or pass repository paths such as `./dev test affected src/world/surface_cube.c`. Make expands the test source lists. The tool ranks names and smaller source sets first, with `--limit 5` per file by default. Review indirect dependencies, cross-module changes and E2E coverage separately.

Build `make voxelcraft` once for the raylib header configuration used by the following offline commands.

```sh
./dev coord 0 262143 131072 1 --body 0
./dev save inspect voxelcraft_save.txt --edits
./dev save diff voxelcraft_save.bak voxelcraft_save.txt
```

`coord` takes face 0–5, cell U and V 0–262143 and optional integer radial height. It prints chunk and local U/V, the unit direction and each neighbor's return edge. Save inspection reads the V32 header, player state and block edits. Surface keys use dimension, body, face, U, V and radial. Cartesian keys use dimension, X, Y and Z. Values use block ID and water volume. The remaining bytes from inventory onwards get a SHA-256 digest only. A matching prefix alone cannot establish that the game can load the file.

Use `./dev artifacts list` to see age, status and file sizes for completed CLI runs. `./dev artifacts clean --days 14` previews eligible runs at least 14 days old. Review the paths and add `--apply` to delete them. Runs containing saves or unrecognized files stay protected. The tools leave reports, editor extensions, incomplete runs and linked assets alone.

Look up fields with `./dev dsl fields stream.surface`. See [DSL editor support](debug-dsl.md#offline-checks) to generate a local VS Code extension.

### Queue overview

Run `./dev jobs` to see both queues, task labels and PIDs, CPU assignments, reservations, legacy GPU locks and why each waiting job is blocked. Positions start at 1 among waiting jobs in each queue. `./dev jobs --json` includes the queue paths selected by `CUBE_CPU_QUEUE` and `CUBE_GPU_LOCK`.

The overview samples Linux counters for about 200 ms using the caller's CPU affinity and cgroup limits. Swap traffic includes reads and writes. It reads each queue separately and leaves stale tickets alone. If a queue is busy, a live ticket is incomplete or Linux counters are unavailable, the command prints the other results and exits with code 2.

Legacy lock estimates and GPU readings are optional. If `/proc/locks` is unreadable, legacy lock counts and occupancy are unknown. GPU load and free video memory appear only when a live job has a complete cached admission sample, shown with its age. Missing estimates appear as `null` in JSON and leave the exit code unchanged. The command never queries the GPU. Run `python3 tests/test_jobs.py` for the offline checks.

### CPU scheduling

For a [multi-seed survey](../tools/survey/README.md), start with `python3 tools/survey/survey.py scan --out build/atlas --dry-run` to inspect the sampling budget. A completed scan saves camera scripts, a terrain map and a geological section for each selected site. Use `verify` to check the published files offline.

Run [survey photography](../tools/survey/README.md#实机摄影选片与出书) directly after `make voxelcraft`. Each group of cameras reserves its own GPU slot. Inspect the resulting images before selecting photographs for the offline atlas.

Run short simulations and offline terrain surveys while another terminal waits for a GPU. The CPU queue works across checkouts on one Linux host and needs no service or display. Build the modules before running the [terrain preview](../tools/probe/README.md#offline-homeworld-terrain-preview).

```sh
./dev cpu status
./dev cpu status --json
./dev cpu run --profile survey --label karst -- python3 tools/probe/terrain_preview.py --seed 1234 --out build/other-karst
```

To check movement without waiting for a graphics slot, run `./dev cpu run --profile simulate -- ./dev scene run --simulate --trace-frames player_strafe_direction`. The [scene runner](debug-dsl.md#build-and-session) inherits the terrain worker limit from the CPU queue. Use the printed run directory to inspect `game.log`, `manifest.txt` and `trace.jsonl`. Keep scenes that need a screen or visual readiness on the GPU queue. For traced runs, the runner checks the path and the opening and closing records. Use the scene verifier to check individual samples. An explicit `exit 124` requires both the script exit and shutdown messages to distinguish it from a timeout.

Use `./dev cpu run --profile simulate -- COMMAND ...` for a simulation. Each job runs at nice 10 or lower priority on separate logical CPUs chosen from its original affinity mask. `simulate` is the default. It requests up to three CPUs, two workers and 768 MiB. `survey` requests one CPU, one worker and 128 MiB. On smaller machines the CPU request shrinks to half the allowed CPUs, with a minimum of one. Memory reservations guide admission. The process can allocate more.

The [admission check](../tools/devkit/cpu_budget.py) reads Linux CPU, memory, swap and pressure counters including cgroup v2 limits. Only the first waiting job samples. Missing counters or insufficient capacity keep it queued. Up to four jobs can run together. Concurrent reservations must fit within 30% of CPU capacity rounded down, with a minimum of one and a maximum of eight logical CPUs. A single job may exceed that share if enough resources are free. JSON status includes the latest cached sample, its age and each job's CPU assignment. `--wait-timeout` defaults to 300 seconds and returns 124 on expiry. Allow at least 0.25 seconds for the first pair of samples.

Keep the command in the foreground and leave its inherited ticket descriptor open. Arguments and exit status pass through. The command receives `CUBE_CPU_LEASE`, `CUBE_CPU_CORES`, `CUBE_CPU_WORKERS`, `CUBE_CPU_WAIT_MS` and `CUBE_CPU_FD`. Forward that descriptor when starting child processes that can outlive their launcher. Use separate commands for CPU and GPU work. Avoid nesting queues or wrapping a resident server in a reservation.

Set `CUBE_CPU_QUEUE` or `--queue PATH` in each checkout to select a private directory instead of `/tmp/voxelcraft-cpu-UID`. Test the scheduler without a game or GPU with `python3 tests/test_cpu_budget.py`, `python3 tests/test_cpu_queue.py` and `python3 tests/test_cpu_queue_e2e.py`.

### GPU scheduling

Use the same queue across checkouts when several people or agents share a Linux workstation. Build and check scripts before joining the queue. Keep image analysis and encoding outside it. The default lock is `/tmp/planet-gpu.lock`. Set `CUBE_GPU_LOCK` in every checkout or pass `--lock PATH` to select another file. Existing exclusive `flock` jobs on that file still work. Acquire the lock once per foreground job.

```sh
./dev gpu status
./dev gpu status --json
./dev gpu run --mode preview --label moire --wait-timeout 300 -- scripts/run-scene.sh --scene-file docs/visual/planet-moire.dsl --resolution 1280x720
./dev gpu run --min-free-vram-mib 3072 -- scripts/run-scene.sh --resolution 3840x2160 volcano_menu
./dev gpu run -- scripts/run-scene.sh volcano_menu
```

Use the default `exclusive` mode for cold starts, saves, large images and [performance comparisons](performance-comparison.md). Run each of those checks in its own process. Choose `preview` only for ordinary previews up to 1280×720 pixels. The command accepts arbitrary arguments and trusts that choice. Keep the command in the foreground with its inherited lock descriptors open. Its exit code passes through. `--wait-timeout` limits waiting in seconds and returns 124 on expiry. The command receives its mode in `CUBE_GPU_LEASE` and its queue time in `CUBE_GPU_WAIT_MS`.

Requests submitted through this queue enter in order. An exclusive job in line blocks later previews. If a legacy `flock` holds the GPU, the first request with no active queue job and no timeout joins the kernel’s lock waiters. Timed requests poll so they can expire. Linux does not guarantee arrival order across the two systems. Use the same queue for every job when ordering matters.

The [admission check](../tools/devkit/gpu_budget.py) allows at most two previews. To admit a second, it checks a single GPU through `nvidia-smi` and reads Linux memory pressure, swap and available memory. Missing or ambiguous readings keep jobs serial. `status` shows the active jobs and why a request is waiting. JSON includes the most recent admission sample while its ticket is live. Checking status does not start a new sample.

For an exclusive job, `--min-free-vram-mib N` requests at least N MiB of free video memory. A positive threshold requires a single readable GPU. The head of an otherwise idle queue has up to 30 seconds to acquire the shared workstation lock and confirm the reading. A shorter `--wait-timeout` still applies. When memory is low the scheduler releases the workstation lock and tries again after a second. A timeout returns 124. An unreadable device fails an explicit request.

The first preview runs alone for at least 2.5 s. Three consecutive samples at least 0.5 s apart must show GPU utilization below 65%, memory stalls at most 2%, swap traffic at most 32 MiB/s and no drop in available RAM or VRAM faster than 256 MiB/s. Until the first preview has run for eight seconds, require 6144 MiB of available RAM and 5120 MiB of free VRAM. Then require 3584 and 3072 MiB respectively. These thresholds guide admission. Running jobs can still allocate more memory.

Run `python3 tests/test_gpu_budget.py`, `python3 tests/test_gpu_queue.py` and `python3 tests/test_gpu_queue_e2e.py` to check the policy and local lock behavior without a game or GPU.

For repeated shots, start `./dev debug-view serve --gpu-queue` once. Add `--shader-preview` to compare local shaders. Other clients in the same checkout can use `./dev debug-view status` and `./dev debug-view capture ring --mode clay`. To share across checkouts, use the same explicit `--run-dir PATH` for the server and every client. Give requests to the server directly. Avoid an outer `gpu run` or `flock`. On Linux, the CLI rejects an inherited `flock` on the same file before startup or capture. You can still read `status` while holding that lock.

The server joins the queue during startup and once per request, including both shots of a comparison and any shader change. At 1280×720 pixels or fewer it requests `preview`. Above that pixel count it requests `exclusive`. Between requests the process keeps its RAM and GPU resources while releasing the queue. Choose either `--gpu-queue` or the older `--gpu-lock PATH` for exclusive access. With neither option the server runs independently.

Scheduled captures record `local_queue_ms` for time inside the session before requesting the GPU, `gpu_wait_ms` for admission and `capture_ms` for the shot. `queue_ms` is the sum of both waits. Startup has its own `startup_queue_ms`. Check the panel for waiting reasons and the age of the last resource sample. Run `python3 tests/test_view_gpu_queue.py` to exercise both modes and failure recovery without starting the game.

At 3840×2160 pixels or more, scheduled Debug View sessions check for 3072 MiB free at launch and 1536 MiB free before each request. The running game already holds part of its allocation. Both shots in a comparison share the check. Each 4K [exhibit recording](../tools/exhibit/README.md) starts a new game and uses the launch threshold. These estimates leave headroom for the desktop. They do not cap allocations. If the first reading is unavailable, these tools warn and rejoin the queue for exclusive access with a `null` reading. After a low reading they require a successful recheck.

### Debug View

For day-to-day camera and material checks, build the game and start `./dev debug-view serve` once in your Wayland session. Open the printed loopback URL or send requests from other terminals in the checkout. The local panel and CLI share one hidden game process and one queue. Keep the URL private. Use Ctrl-C in the serving terminal to close the game.

```sh
./dev debug-view status
./dev debug-view capture ring
./dev debug-view capture ring --mode clay
./dev debug-view compare canyon --mode clay --fov 90
./dev debug-view capture canyon --light 0.5 --fog 0.125 --exposure -1 --fov 90
./dev debug-view capture hall --mode normal
./dev debug-view capture cliff --mode albedo
./dev debug-view capture forest
```

Choose **一键对照** or run `./dev debug-view compare` with the same arguments as `capture`. A uses the built-in `final` pass with default light, fog and exposure. B uses your settings. The pair holds the same camera, field of view, world and simulation tick. Other clients wait until both shots finish. If B fails, A stays in history.

The CLI returns `a` and `b` with separate reports. B’s `baseline_id` identifies A. The pair counts the wait once on A and adds the two capture times.

To compare existing pictures, choose A and B in the history menus. Drag the divider or use the arrow keys on the canvas. Use 1∶1 to inspect individual source pixels. When automatic capture is enabled, releasing a slider schedules a request. Further changes replace the pending local request. The panel warns when the lens, pose or simulation tick differs.

Choose a [fixed view](../tools/devkit/view_scenes.py) for the pass you need. `status` lists the available passes in `supported` and the corresponding local cameras in `nearby`.

| View | Passes |
| --- | --- |
| `ring` (ridge) and `canyon` (lake) | `final`, `clay`, `shadow` |
| `hall` (ring interior), `cliff` (canyon wall) and `forest` | The three above plus `albedo`, `normal`, `ao`, `diffuse`, `specular` |

The five material passes only draw nearby geometry. The panel disables them for distant cameras and selects `final` if the current pass is unavailable after a camera change. The CLI and API reject unsupported combinations before queuing. The interior and wall are in shade, so their shadow and specular passes can look nearly black. Use `forest` for sunlit surfaces.

Omitted settings use the selected view's defaults. Repeating a view holds the camera and simulation tick. Changing views resumes the simulation while terrain loads, so a return visit can show different clouds or wind. In `canyon` the camera moves 500 m ahead of the player. The script checks `camera.surface_ready` and render coverage there. The player's `coverage.cube.local_terrain_ready` can remain false. Use a separate gameplay scene to check landing or collision.

For `final`, `clay` and `shadow`, Debug View waits for the last terrain update and any deferred landscape shadow refresh. A report with `render.coverage.landscape_pending=0` can also mean shadows were disabled or unavailable. See the [DSL field reference](debug-dsl.md) for the refresh counters.

The panel reports queue and capture times separately. Startup includes entering the world. The first capture also positions the camera and waits for coverage. Each picture carries [timings from the engine](debug-dsl.md) for scene preparation, the captured frame, readback, PNG encoding and file output. Use independent processes for cold starts, saves, executable changes and [performance comparisons](performance-comparison.md).

`batches.jsonl` records each request admitted to the local queue, including failures. A comparison counts as one batch. `shots` lists the published IDs in `history.jsonl`, including A if B failed. Invalid input and a full local queue are rejected before admission. `status` reports the last finished request in `last_batch` and keeps `batch_stats` for the session even after older shots leave the panel.

`submitted_ms` is relative to session creation. `total_ms` runs from submission through verification and publication, excluding HTTP delivery and the batch log write. `service_ms` covers the acquired slot and is absent if the request never acquired one. Compare successful batches over the elapsed time from the first submission to the last completion. Summing individual waits double counts overlapping requests. The gallery checks reports and publishes files after releasing the slot.

Both `--gpu-queue` and `--gpu-lock PATH` enable `--debug-idle-png`. Check `idle_png` in `status` or `session.json`. A batch records `released_on_cpu=true` when the server releases the slot on the engine's idle signal. `service_ms` ends at that release. `total_ms` continues through PNG output and report verification. For A/B, the server keeps the slot through A's encoding and B's final frame. Other processes can use the GPU while B is encoded. Other clients of the same renderer wait for publication. Always check `ok` and `shots` because writing can still fail after release.

The default session writes a new directory under `.cubetest/debug-view` or `$CUBE_DEV_HOME/debug-view`. To share a different directory pass the same `--run-dir PATH` to `serve`, `status`, `capture` and `compare`. Start with an empty or new directory. Set `--binary PATH`, `--resolution 1280x720` or `--timeout SECONDS` on `serve` before starting the game. If other jobs coordinate GPU access with `flock`, pass `--gpu-lock PATH` to `serve` for the same file. It holds the lock during startup and each request, releasing it between requests. Avoid wrapping that server in another acquisition of the same lock. Idle sessions keep resources resident.

`session.json` records the URL, game PID, executable digest, settings and output directory once startup completes. `status` returns the most recent 48 captures without waking the game. `history.jsonl` records all successful shots and their paths under `shots/`. The original files remain in `screenshots/` and share storage through hard links. Leave them in place while recording. A failed DSL block, missing capture or inconsistent report stops the game to prevent stale comparisons. Check `game.log` and restart with a new directory. `start.dsl` holds the initial state and `replay.dsl` logs every submitted block, including a failed request. For a long session, replay just the relevant blocks after the initial setup to stay within DSL limits.

For local fragment shader experiments, start `./dev debug-view serve --shader-preview`. It exports `world.frag` and `water.frag` into the session directory shown in the terminal. Capture a baseline with `./dev debug-view capture canyon`, pin it as A, then edit the local copies. Choose **重载本地副本** and capture B, or run `./dev debug-view capture canyon --shader reload`. For an uninterrupted comparison with the built-in programs, run `./dev debug-view compare canyon --shader reload`. Each reload reads both files just before the preview shot. Keep edits coordinated across clients. Use only trusted shader code. The panel accepts the choices `builtin` and `reload` and keeps the files local.

Omitting `--shader` restores the built-in programs for that request. The history records `shader.active` and `shader.revision` from the engine. The revision counts successful reloads within the session. If the engine rejects a reload, it keeps the last working programs. During a comparison these are the built-in programs used for A. Check `game.log`, fix the files and try again. A missing or inconsistent reply still stops the session. Keep your own copies of edits you want to reproduce. The replay script records the commands and does not archive GLSL.

Run the following checks from the repository root. The first four work without the game. The panel check uses headless Chromium, selectable with `CHROMIUM`. The final test starts one real game and checks six captures, parameter restoration, an uninterrupted comparison with another client waiting and process cleanup.

```sh
python3 tests/test_view_engine.py
python3 tests/test_view_scenes.py
python3 tests/test_debug_view.py
node tests/debug_view_panel.cjs
python3 tests/test_debug_view_e2e.py
```

To reproduce the offline film and photo gallery, follow the [capture and packaging guide](../tools/exhibit/README.md). Use `python3 tools/exhibit/exhibit.py list` to inspect the shots and `./dev dsl check tools/exhibit` to validate the scripts before recording.

## Graphics and scene replay

Find a scene offline with `scripts/run-scene.sh --list volcano`. Use `python3 tests/test_run_scene.py` to check the runner without starting the game.

Use an active Hyprland session with a Wayland socket under `XDG_RUNTIME_DIR`. The default hidden run still needs the session GPU. Build first, then use [the scene runner](../scripts/run-scene.sh) to keep saves, settings, screenshots and traces in a separate directory.

```sh
make
scripts/run-scene.sh --append-dsl 'assert !geology.enabled' volcano_menu
scripts/run-scene.sh --scene-file docs/visual/pine-bay-windmill.dsl
```

Inspect the printed run directory and its `manifest.txt`. The [windmill scene](visual/pine-bay-windmill.dsl) asserts window isolation. Keep it hidden. Use `--interactive` with a scene intended for manual exploration.

| Scenario | Target |
| --- | --- |
| Short controls and rendering smoke test | `make test-debug-graphics-e2e` |
| Chunk diagnostics and plugin reports | `make test-chunk-diagnostics-e2e` |
| Polar movement | `make test-polar-e2e` |
| Projected walls and decoration collisions | `make test-cube-vertical-geometry-e2e` and `make test-cube-decorative-collision-e2e` |
| Surface transitions and rejected save headers | `make test-surface-topology-e2e` |
| Fresh-process Homeworld restore and cell edits | `make test-cube-v30-reload-e2e` and `make test-v30-cell-reload-e2e` |
| Combined gameplay and graphics suite | `make test-e2e` |

For a custom scene, follow the [complete DSL example](debug-dsl.md#complete-example). Use `--debug-script PATH` for a file or `--debug-stdin` for a live session. Check [process lifetime](debug-dsl.md#process-and-stdin-lifetime) before combining them. The [DSL reference](debug-dsl.md) covers trace sampling, commands, typed fields and troubleshooting. Extend it alongside any new debug command.

## Performance

`build/normal/voxelcraft --perf --perf-report PATH` runs a deterministic route. `--perf-baseline PATH` checks a compatible report from the same window mode. Mesh bytes estimate raylib buffers. They do not measure driver VRAM. Use `make -s benchmark-chunks` for the [mesh benchmark](terrain-performance.md) in isolation.

For a comparison, keep the renderer, site and workload fixed. Save three independent runs per side. Follow the [comparison procedure](performance-comparison.md) and select a matching [archived baseline](performance/README.md). When a counter needs more detail, use the [probe driver](../tools/probe/README.md) to verify the sampled location.

To recheck [Homeworld G4](performance/motion-2026-12-13/README.md) from archived reports, run the following commands from the repository root. The first checks all ten sites and capture coverage. Use `--site` once per site for a focused performance check that skips capture coverage. Exit code `1` indicates a failed gate and `2` indicates invalid input. Run `python3 tests/test_homeworld_g4.py` to verify the archived decisions.

```sh
record=docs/performance/motion-2026-12-13
python3 scripts/check-homeworld-g4.py "$record/baseline" "$record/v8final"
python3 scripts/check-homeworld-g4.py "$record/baseline" "$record/v8final" --site corner --site seam
```

## Homeworld assets

The shipped GLB files work without Blender. The following commands regenerate both the editable Blender source and the runtime model. Save any manual changes to [nature.blend](../assets/models/homeworld/nature.blend) or [windmill.blend](../assets/models/homeworld/windmill.blend) first.

```sh
blender --background --factory-startup --python-exit-code 1 --python assets/models/homeworld/build_nature.py
python3 assets/models/homeworld/check_nature.py
bash tests/test_home_nature_e2e.sh
```

```sh
blender --background --factory-startup --python-exit-code 1 --python assets/models/homeworld/build_windmill.py
make test-one TEST=test_windmill
python3 tests/test_windmill_e2e.py
```

See the [landscape plan](../todo/12-natural-landscapes.md#风车复拍) for camera positions and comparison images.

## Documentation and hooks

`make hooks` installs the [pre-commit hook](../tools/git-hooks/pre-commit) in this clone. It checks the staged tree with `make check-docs`. Changes under `src/`, `mk/` or to the Makefile also trigger `make docs-probe` in a Wayland session. With `SKIP_DOCS_PROBE=1` or no session, the hook reports a skipped runtime check.

The [runtime probe](../scripts/docs-probe.mjs) normally checks the ready line, fields and command replies in one launch. To inspect a failure, run `./dev gpu run -- node scripts/docs-probe.mjs --require-display --keep` after building the game. This queues only the runtime check and preserves the generated scenes and logs. Use `--batch N` to cap fields per scene. A failing statement can trigger further launches to check later entries. The original failure still counts. Run `node --test tests/test_docs_probe.mjs` to exercise these paths without a display.

Follow the [documentation rules](documentation-rules.md) when adding a page or resolving a stale document warning. Register the page in [doc-claims.json](doc-claims.json) and link it from the [documentation index](README.md) or the relevant topic index.
