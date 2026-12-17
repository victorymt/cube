# Voxelcraft

Voxelcraft is a voxel sandbox built with C and raylib. Build on a spherical Homeworld, explore caves and coastlines, or fly to another planet. The new Homeworld has a 1,048,576 metre equator. Terrain streams around you as you move, with a 32 km distant view that grows as you climb. At sunrise the distant ridges turn amber. Snow peaks and ancient structures rise through moving layers of cloud. Climb above the atmosphere to see the night side and the blue edge of the planet. Walk across frozen lakes near the poles or follow a river to the warmer coast. World saves preserve your edits across trips.

[Play](#run) · [Controls](#controls) · [Saves](#saves) · [Developer guide](docs/development.md) · [中文文档导航](docs/README.md) · [Project status](STATUS.md)

## Run

**Playing a Linux release**

Extract the archive, open a terminal in the directory containing `voxelcraft` and `assets/`, and run `./voxelcraft`. Keep the assets beside the executable. Use a writable working directory for saves and screenshots.

**Running from source**

Run `make prerequisites` from the repository root. Install the missing packages it lists, then run `make run` to build and launch. The first build downloads and verifies raylib. See [Build](#build) for offline setup.

**Starting a world**

Choose **Varied** for forests, glacial peaks and coastal cliffs or **Flat** for building and image import. In varied terrain the game looks for a wooded path facing a distant ring. Walk forward into the clearing and rise above the trees for a better view. If the survey finds no clear trail, the game searches for dry footing elsewhere. Enter a seed or select **Random**, then click **Start** or press `Enter`. Use `F1` for help. To resume a saved world, press `F9` during play before saving over it.

## Controls

### Movement and view

| Input | Action |
| --- | --- |
| `WASD`, `Shift`, mouse | Move, sprint and look around. |
| `Space`, `Left Ctrl` | Jump or surface, dive. Look down while swimming forward to dive. |
| `W` + `Space` / `Left Ctrl` | Climb or descend rough rock and stacked Wood Lattice. Strafe with `A` and `D`. |
| `F`, then `Space` / `Left Ctrl` | Toggle floating, then ascend or descend. |
| `Tab` | Release or capture the pointer. |
| `F4`, `[` / `]` | Switch camera view, decrease or increase local view distance (1–12 chunks). |
| `M` | Open the surface map on Homeworld or a planet, or the star map in space. |
| Mouse wheel, `Page Up` / `Page Down` on a surface map | Zoom between 256 m and 131.1 km north to south. Drag the flat map to pan. Press `R` to return to your position. |
| `V` on the regional map | Switch between flat and 3D views. Drag to orbit or use `Q` and `E` to turn and `Up` and `Down` to tilt. Pan with `WASD`. |
| Right-click, left-click on a surface map | Create or edit a waypoint, then click its pin on the chart or globe to toggle navigation. |
| `G` on the Varied Homeworld map | Open or close **Geology**. Click the map to pin a site. Switch layers with `[` and `]`. Drag along the core or press `Left` and `Right` to inspect depths from 0 to 64 m. |
| `T`, `H` on foot | Look through a 4× scope, then mark the selected monument for navigation. |
| `C`, `J` on the map | Toggle contours, open the field log. Use `N` to record a site, `Enter` to navigate and `E` to edit. |
| `N`, `B` | Lock or release an organism for scanning, open or close the Biology Atlas. |
| `C` | Toggle the planetary scanner on a planet. |
| `F6`, `F7` | Pause or resume the day cycle, cycle the weather. Clouds fade gradually after a change. |
| `Esc` | Pause the world. Resume, save, change graphics and audio, return to the menu or save and quit. |
| `-` / `+` | Adjust master volume. |
| `F3`, `F10` | Toggle the debug display, capture a PNG and matching text report in `screenshots/`. |

On **Varied** Homeworld, distant mountains and coastlines appear automatically at every distance setting. Fly above the trees on a clear day for the [longest views](docs/visual/pine-bay-distance.jpg). Increase local view distance to see more detailed blocks and trees nearby.

### Building and inventory

| Input | Action |
| --- | --- |
| Left click | Break and collect a block or attack a creature. |
| Right click | Place the selected block at the preview, or use a door, album, portal or ship. |
| Middle click | Assign the targeted block type to the selected hotbar slot. |
| `1`–`0`, mouse wheel | Select a slot. The initial order is grass, dirt, stone, wood, plank, sand, snow, glass, water and spaceship. |
| `E` on foot | Open the inventory. Browse **All items** or **Owned**, sort by count, and drag to reorder or bind a slot. Close with `E` or `Esc`. |
| `K` | Cycle through Blue Brick, Blue Roof Tile, Red Lacquer Wood, White Plaster, Dressed Stone and Wood Lattice. |
| `Ctrl+Z` / `Ctrl+Y` | Undo or redo block edits. |

Press `P` to open the photo album. Use `Enter` to add a local image, the arrows or wheel to browse, `Space` to paint the selection in blocks and `Delete` to remove it. You can also place an album block and right-click it to open the collection.

In Flat mode, press `I` and enter or paste a local image path. `Tab` switches between grayscale relief and flat color. Adjust precision with `[` / `]` or `-` / `+`, then press `Enter`.

On Homeworld press `F2` for a free camera. Move with `WASD`, rise with `Space` and descend with `Left Ctrl`. Aim with the mouse, zoom with the wheel and change speed with `Q` or `E`. Use `R` to reset the view, `F10` to capture it and `F2` or `Esc` to return. Simulation resumes once the terrain around your character is ready.

In photo mode, press `F1` to see the current settings. Use `1` and `2` to weaken or strengthen sunlight and shadows, `3` and `4` to decrease or increase fog, and `5` and `6` to adjust exposure. Press `0` to clear those changes while keeping your framing. Leaving photo mode also restores the original lighting.

### Spaceflight

Select a map marker on Homeworld and board your ship. The flight display shows which way to turn and how far the target is along the surface. The arrival estimate follows your current approach speed. When the brake cue appears, check your altitude and the terrain ahead before slowing down.

On Homeworld, press `0` to select your starter ship and aim at level ground. A green outline marks a spot with room to launch. Right-click to deploy, then right-click the hull to board. Brake within 1.5 m of a supported landing area and press `E` to step outside. Climb to 400 km to enter the solar system. Near Earth, press `E` to return to Homeworld orbit, then pilot the descent from 396 km over your departure point. Press `E` or `Esc` during alignment to take control sooner. On other solid planets, `E` starts an assisted landing.

| Input | Action |
| --- | --- |
| `WASD`, mouse, `Space` / `Left Ctrl` | Apply thrust, steer, rise or descend. |
| `F`, `X` | Toggle braking assist in manual flight, toggle cruise. On spherical Homeworld, cruise starts at 150 m/s. |
| `W` / `S` in cruise | Raise or lower the speed setting. At zero, use `Space` / `Left Ctrl` for a vertical climb or descent. |
| `Left Shift` on spherical Homeworld | Cancel cruise and brake to rest. The panel shows stopping distance in metres and trip length in kilometres. |
| `G` above Homeworld | Fly to the selected map pin and hold above it. Press again to brake or steer to take over. |
| `U` above Homeworld | Land vertically on the spot below. Press again to cancel and brake. |
| `Q`, `G` in space | Lock a planet, start or cancel navigation. |
| `R`, `E` | Refuel, exit the ship or accept a landing prompt. |
| `L`, `O` | Toggle the ship locator or nearby orbital paths. The locator shows the last parked location for a ship in another world. |

For an assisted landing, finish waypoint flight or cancel it with `G`. Hover within 64 m of dry, level ground with room to step out. With the pointer captured, press `U` when the panel shows `PAD CLEAR`. Keep the mouse still during descent. Steering cancels the landing and brakes the ship. Use the movement keys to take over thrust. After touchdown, press `E` to disembark.

During assisted descent, press `X` once to cancel and brake. Press again to start manual cruise. Pausing or opening the surface map preserves the ship’s speed. If you release the pointer with `Tab`, press `Tab` again before using flight shortcuts or `E` to disembark.

On spherical Homeworld, cruise is limited to 280 m/s below 11 km. Higher up it grows to 3,200 m/s. In the standard explorer, allow about 234 m to stop at 150 m/s. The approach panel scans up to 64 m ahead, so start braking early. Cruise follows your view. Leave room for the wings when you approach a pier. At 400 km the game switches to star system coordinates and cancels cruise.

When you enter Homeworld, a terrain progress bar stays up until a complete first view is ready. Distant hills, caves and shorelines continue to gain detail as you explore.

While the terrain bar is visible, your character and ship stay in place. You can still open the map or pause menu. When you return to an area and its wildlife catches up, holding a movement key lets you walk again on the first step after the wait.

## Saves

`F5` saves the world, `F9` loads it and `F8` toggles autosave every 60 seconds. The game also saves on quit. **Back up your world before starting another one in the same directory.** The seed recreates the terrain. It does not restore edits.

| File | Contents |
| --- | --- |
| `voxelcraft_save.txt` | Binary world save, including the seed, player, inventory, edits, ships, ecology, weather, album and map markers. |
| `voxelcraft_save.bak` | Previous world save kept during atomic replacement. |
| `voxelcraft_settings.cfg` | Preferences stored separately from the world. |

The game keeps a separate cache of distant terrain in `voxelcraft-far.bin` under `$XDG_CACHE_HOME` or `~/.cache`. You can leave it out of backups. The game regenerates missing tiles when you play.

This development branch uses a Homeworld with a reference radius of 166.89 km. Saves require V32 with Homeworld topology `cube-grid/2`. Start a fresh world for earlier formats and for V32 saves with the 4096-cell faces. A rejected load leaves the live game and the file intact.

## Features

- **Landscapes** include plains, forests, deserts, snowfields, mountains, caves, ore veins, canyons and underwater reefs. Wind moves foliage and turns windmills on exposed ledges.
- **Building** includes slabs, stairs, doors, fences, panes, torches and a block palette for image imports. Explore villages, abandoned mineshafts, dungeons and desert temples. An obsidian frame with a portal block opens a route to the Nether.
- **Weather and geology** shape visibility, lighting and water reflections. Rain, snow, lightning and seasonal changes affect the world. Volcanic vents feed lava flows that cool, react with water and leave deposits.
- **Ecology** tracks regional populations, migration, nutrients and inherited traits. Watch grazing animals by day and encounter zombies and skeletons at night. Environmental audio changes with the weather and your surroundings.
- **Space** connects named star systems, orbiting planets and mineable asteroids. Solid planets have distinct terrain, gravity, materials and atmospheres. Gas giants have no solid landing surface.

## Build

`make` or `make voxelcraft` builds `build/normal/voxelcraft`. The bundled raylib supports X11 and Wayland. For an offline build, place the pinned archive in `build/raylib/` as described in the [developer guide](docs/development.md#build-options).

## Test

For a local change, run the matching test, for example `make test-one TEST=test_player_collision`. For documentation edits, run `make check-docs`. See [Choosing tests](docs/development.md#choosing-tests) for graphics, shared interfaces and release checks.

## Architecture

For paired screenshots of the live landscape with and without surface colours, run the [clay scene](docs/visual/planet-clay.dsl). `hud visible off` hides the overlay for clean captures. `hud visible on` restores it.

To compare the normal view with a fixed voxel reference, replay the [Pine Bay scene](docs/visual/pine-bay-lod-sample.dsl) using the [debug DSL](docs/debug-dsl.md).

To check movement or collisions without a display, run `build/normal/voxelcraft --debug-simulate --debug-script tests/scenes/player_strafe_direction.dsl`. See [windowless simulation](docs/debug-dsl.md#running-the-simulation-without-a-window) for supported commands. In a windowless script, `ui key enter` starts play and `ui key escape` pauses or resumes it. During landing, Escape completes the approach.

For repeated visual checks, `build/normal/voxelcraft --debug-stdin --debug-on-demand` keeps one hidden session ready and suspends the frame loop between requests.

To switch between the ring, rift and forest in one running process, start `./dev debug-view serve --gpu-queue` and open the local [Debug View panel](docs/development.md#debug-view). The panel shows queue waits and capture timings. Other GPU jobs can start while the game encodes the last PNG of a request. Run `./dev jobs` to check both CPU and GPU queues.

The source tree includes the [architecture overview](docs/architecture-overview.md), [decision records](docs/decisions/README.md), [debug DSL](docs/debug-dsl.md), [performance records](docs/performance/README.md) and [roadmap](todo/00-roadmap.md). The [documentation index](docs/README.md) groups references by task. See [asset credits](assets/LICENSES.md) for licenses.
