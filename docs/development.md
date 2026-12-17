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

Follow the [documentation rules](documentation-rules.md) when adding a page or resolving a stale document warning. Register the page in [doc-claims.json](doc-claims.json) and link it from the [documentation index](README.md) or the relevant topic index.
