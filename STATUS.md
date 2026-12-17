# Status

Gameplay evidence through **2026-12-17**. The [documentation index](docs/README.md) links to the contracts and guides. The [verification log](docs/history/verification-2026-12-13.md) preserves the individual runs, including failures and later retests.

## Current work

**Planetary scale.** The [release plan](todo/16-planetary-scale.md) tracks coverage, motion, terrain and flight. Surface coverage indexes only resident columns. The [motion regression](tests/test_player_collision.c) checks small steps near the longitude seam. Spherical saves use the same double-precision position as movement, including the part below the resolution of the local float.

Homeworld now has 262,144 cells on each face and a reference radius of 166.89 km. Saves through V31 require a fresh world. The [terrain test](tests/test_terrain_cube.c) checks a lake at 2,244 m, a walkable ridge at 2,391 m, a 4,512 m summit in the same range and an 8,251 m snow peak on another divide. The [current replay](docs/visual/planet-relief.dsl) starts on foot in the forest, then visits the alpine shore and three orbital altitudes. The [Snowpeak Lake images](docs/visual/snowpeak-lake-comparison.jpg) and [ten-view replay](tests/test_snowpeak_lake_e2e.py) document the earlier grid. Their locations need fresh captures for the new terrain.

The [clay replay](docs/visual/planet-clay.dsl) pairs ten normal and grey views from the forest to 320 km. The [image check](tests/test_planet_clay_e2e.py) compares cameras, LODs, draw counts, triangles and channel equality, then verifies that the hotbar returns. These scenes use fixed camera placements for visual inspection.

The [atmosphere replay](docs/visual/planet-air.dsl) covers dawn to midnight over the ring and a changing terminator at 180 km. The [image test](tests/test_planet_air_e2e.py) checks the ring opening, limb colour, emptiness of space and which side of the planet receives daylight.

The [forest departure](docs/visual/planet-deploy.dsl) starts on foot with a ship in the inventory. The [hangar replay](docs/visual/planet-docking.dsl) covers disembarkation, saving, reboarding and loading in the air. V32 stores the vehicle on Homeworld even when the player travels to another body.

The [discovery replay](docs/visual/planet-discovery.dsl) starts in the forest with the starter ship in the inventory. The player records the clearing, locks a radio signal through the scope and flies to the ring. On the return leg the pilot selects the clearing from the field log, steers back to the launch site and descends within range of landing assist. The [route check](tests/test_planet_discovery_e2e.py) compares both stops with the recorded pins and follows the walk back to the starting point.

The scope shows `RADIO LOCK` when the reticle covers a signal. A mountain or a tree can still hide the structure. The [short check](tests/test_planet_discovery_e2e.py) presses `H` off target, centres the signal and checks that the old aiming prompt disappears.

The [waypoint replay](docs/visual/planet-autopilot.dsl) exercises automated ascent, flight and braking. On foot the [climb](docs/visual/planet-climb.dsl) and [swim](docs/visual/planet-swim.dsl) use ordinary movement inputs. The [camera test](tests/test_camera_motion_e2e.sh) checks manual aim through sprint, jump and recovery from obstruction.

The [island landing replay](docs/visual/planet-landassist.dsl) checks that `U` respects pointer capture. The pilot cancels three times, descends vertically and stays aboard until touchdown. The [collision tests](tests/test_player_collision.c) cover gaps under the hull, liquids in the descent path and water at the exit.

The [loadout replay](docs/visual/planet-loadout.dsl) compares the 12-tonne explorer with a 48-tonne test configuration on the same hull. It checks acceleration, turning, stopping and the return to a missed pin. The [laden landing](docs/visual/planet-landassist-laden.dsl) repeats the island descent with the extra payload. Loadout selection is available through the debug DSL.

The [input tests](tests/test_ship_state.c) send a single command through frames with zero to three physics steps. The [island landing](docs/visual/planet-landassist.dsl) checks the pause menu, map, pointer capture and an `X` cancellation during descent.

A rejected save leaves the current flight controls intact. The [topology replay](tests/test_surface_topology_e2e.sh) appends a byte to a valid save while the ship is following a waypoint with a test payload. It checks that the failed load preserves both the payload and navigation. Loading the original restores the explorer and engages the brake.

The [flight solver](src/world/flight_motion.c) sweeps a 4.4 m square, 1.8 m high envelope over the physical Homeworld. The [pier replay](docs/visual/planet-hull.dsl) tests a collision, reverse thrust and touchdown. The [cave replay](docs/visual/planet-vault.dsl) checks the ledge over a wing. The [coastal descent](docs/visual/planet-coast-perf.dsl) checks a 174 m/s flight ahead of terrain workers. In an unpublished column the ship can cross a cell if the generated terrain and decoration limits guarantee clear air. Otherwise an unknown cell stops flight.

The [single-worker departure](tests/test_planet_departure_e2e.py) repeats the forest climb at 148 m/s. The hull and camera check nearby tree roots, including crowns from a neighbouring face, when a column below 2,304 m has yet to arrive.

The [distant terrain cache](src/world/surface_far_cache.c) checks which generator produced each tile. Two builds can share a cube version and still generate different heights. The [cache test](tests/test_far_cache.c) alternates two fingerprints in the same disk slot and checks the heights after each switch. The [terrain test](tests/test_terrain_cube.c) also checks terrain mode and planetary roughness.

Below a floating island the [streamer](src/world/chunks_cube.c) can publish an empty section when that entire section fits between the highest ground or water and the lowest slab. It restores edits and water before exposing the section. The [generation test](tests/test_cube_generation.c) unloads and revisits the gap and checks the rock above it.

The [gorge check](tests/test_planet_grand_expedition_e2e.py) looks for sky-coloured pixels below the saddle in the clay view. The [cliff sampler](src/world/terrain_cube.c) follows deep dry passages in steep ground when the column has no explicit layers. It can miss a thin rock partition or a narrow tunnel between samples.

Distant cells up to 64 m across use two triangles per horizontal face unless they meet a finer mesh. The [surface tests](tests/test_surface_contract.c) check the ground, cave floor, ceiling and water at cube corners on all six faces.

Distant land and water meshes can each use 28 bytes per vertex when the world shader is ready and every texture coordinate can be packed exactly. The [packing test](tests/test_cube_generation.c) checks the original positions and the 32-byte fallback for a subdivided edge.

The [aliasing replay](docs/visual/planet-moire.dsl) takes four views each of the ridge and ring, the rift and the birch grove. The [comparison](tests/test_planet_moire_e2e.py) measures brightness errors, changes between frames and edge contrast against matching views rendered at twice the width and height.

The [cave lake replay](docs/visual/planet-water-coverage.dsl) moves the camera over four frames. The [water check](tests/test_planet_water_coverage_e2e.py) looks for abrupt changes in brightness across the water and between views in two fixed parts of the image.

At grazing angles, the [world shader](src/presentation/world_renderer.c) blends block textures toward their tile average. The blend fades as the narrow side of a pixel’s footprint grows from half a texel to one texel. White monument tiles keep their original sample. The [albedo check](tests/test_render_debug_modes_e2e.sh) compares the average red channel and its variation in two strips of grass near and far from the camera.

Exposed walls in high rifts and inland headlands use the same rock layers up close and in the distance. The [surface test](tests/test_surface_contract.c) checks three bands of rock on a 40 m rift wall and compares the upper 320 m of sampled columns at six grid spacings.

If the lighting shader is lost during a quality change, the horizon discards the old packed coordinates and pending uploads. The [fallback test](tests/test_render_horizon.c) simulates the loss both before and after publication and checks that the renderer releases all samples.

During visible terrain loading, the [arrival check](tests/test_planet_first_cover_e2e.py) follows position, velocity and simulation steps through the first playable frame. The [autopilot replay](docs/visual/planet-autopilot.dsl) waits for that frame before testing flight controls.

The [first terrain replay](docs/visual/planet-first-cover.dsl) covers a fresh world, a jump to the coast and a reload. The [frame check](tests/test_planet_first_cover_e2e.py) matches the first complete terrain set to the frame trace and looks for exposed sky across one patch of water and two island faces.

The [moving horizon test](tests/test_render_horizon.c) checks coverage while workers fall behind at a changing boundary. The [arch image check](tests/test_planet_cruise_e2e.py) looks for exposed sky below the ship in both directions.

The [76-view expedition](tests/test_planet_expedition_e2e.py) starts on foot in the forest. The pilot crosses the ring, lands inside a pier, walks on the deck and boards again. After a climb to 304 km the pilot descends over that pier, flies another 22.8 km to the clearing and walks back to the starting point. The [scene](docs/visual/planet-expedition.dsl) uses one vehicle with its original fuel supply and no repositioning commands.

The [transfer replay](docs/visual/planet-transfer.dsl) starts at 394 km for a separate boundary test. It enters the solar system twice, checks both timed and skipped alignment and returns under pilot control to the same pier. The [15-view check](tests/test_planet_transfer_e2e.py) compares altitude, distance, fuel, coverage and the original fractional coordinates. A direct crossing at 400 km and return at 396 km can reuse all 96 completed terrain tiles. The [cloud crossing](docs/visual/planet-transfer-cloud.dsl) checks that the same cumulus field remains visible from space. A cold load in space rebuilds terrain, water and monuments from the saved seed and return site. It starts with clear skies and the first frame can still be incomplete.

The [continuous ascent](docs/visual/planet-ascent.dsl) starts beside a ring, brakes above 285 km and returns to a streamed footprint. A published column can answer queries above the highest generated surface without waiting for workers. Edits and separate monument collisions still apply.

The [polar replay](docs/visual/planet-pack-ice.dsl) checks water beneath the ice on a lake and the ocean, then observes the ice margin from 3 km and the polar cap from 330 km. The static ice cover follows latitude and seeded temperature variation. River channels remain open. The [coast replay](docs/visual/planet-coast-perf.dsl) also checks the view from 6 km up, where a few metres of rock once filled an entire offshore patch. The [sampling regression](tests/test_surface_contract.c) checks the navigable channel, the rock at full resolution and a distant caldera.

The [cruise replay](docs/visual/planet-cruise.dsl) flies through a rock arch at 150 m/s, brakes and returns. The speed limit rises from 280 m/s near the surface to 3,200 m/s in orbit. The ship panel reports metres per second, stopping distance, altitude and distance travelled.

The [exhaust replay](docs/visual/planet-exhaust.dsl) checks the cockpit during a 148 m/s climb and both external nozzles at three thrust settings. Sparks move in metres relative to the hull. The [image test](tests/test_planet_exhaust_e2e.py) checks the sky for flashes and each plume for a visible response.

The [convoy replay](docs/visual/planet-convoy.dsl) follows three maintenance ships through the ring. [The image test](tests/test_planet_convoy_e2e.py) tracks the silhouettes relative to the rim. These ships provide a visual scale reference. They have no collision or interaction.

The [sky renderer](src/presentation/render_sky.c) scales the sun, moon, stars and atmospheric glow with viewport height. The [drawing tests](tests/test_planet_texture_resources.c) check the projected centres, disc sizes, crescent offset and halo at 720p, 1080p and 2160p.

The [shadow replay](docs/visual/planet-shadows.dsl) pairs seven daylit views with shadow visibility. The [image test](tests/test_planet_shadows_e2e.py) follows a ring shadow across a lakeshore, a viaduct spanning the valley and the unlit side of a ridge. Medium and high quality cache one 40.96 km projection in addition to local shadows.

The [vertical flight](docs/visual/planet-cloud-flight.dsl) checks the cloud shadow, distant ridges and the ship on both legs. The [island flight](docs/visual/planet-horizon-flight.dsl) samples consecutive frames during acceleration and cruise. Its [image test](tests/test_planet_horizon_flight_e2e.py) checks for holes, flashes and coarse steps as the remote mesh takes over.

The [cloud replay](docs/visual/planet-clouds.dsl) follows a cumulus deck from below to above, then looks down at altocumulus from 26 and 180 km. The [forest replay](docs/visual/pine-bay-cloud-flight.dsl) waits for the last fading cloud to clear before taking the first of [seven views](tests/test_cloud_flight_e2e.py). It then checks a single cumulus layer from below, inside and above, followed by the same ridge in heavy rain. The coast replay uses a tidal shelf on the new grid.

The [reentry replay](docs/visual/planet-reentry.dsl) crosses the top editable layer at 16,384 m in both directions and moves at 50 km. The [cascade replay](docs/visual/planet-cascades.dsl) follows a river over two ledges. The [generated chunk test](tests/test_cube_generation.c) checks the falling water column and clearance above the upstream channel.

The [cavern landing](docs/visual/planet-cavern-bank.dsl) descends a collapse shaft, lands on a dry limestone bench, visits the lake on foot and flies out through the same opening. The [image check](tests/test_planet_cavern_bank_e2e.py) looks for sky through the walls at three fixed views. The [sea cave](docs/visual/planet-littoral.dsl) has a flooded channel and a dry shelf. The [habitat replay](docs/visual/planet-terrain-site.dsl) checks riverbank grasses and lichen against natural ground samples.

The [regional landscape replay](docs/visual/planet-provinces.dsl) crosses a flooded rift, an ice front, a high lake, a volcanic island and a sea cliff. The [terrain test](tests/test_terrain_cube.c) checks the two canyon rims, 11.92 km of uninterrupted lake water and the thickness of the ice. These are seed-specific measurements along sampled profiles.

The [dry gorge flight](docs/visual/planet-grand-expedition.dsl) takes the longer route from the forest to the ring. The same ship flies beneath a floating island, crosses the clouds, follows a channel between two spurs and climbs past the summit. The [route check](tests/test_planet_grand_expedition_e2e.py) compares 14 of its 79 views with matching clay captures. A [frame trace](tests/test_planet_flight_trace_e2e.py) checks coverage from boarding through the walk home. The flooded rift has a separate flight from a fixed starting point.

The [terrain preview](tools/probe/README.md) plots sampled elevations and vertical sections at verified surface addresses. The [ring inspection](docs/visual/planet-modules.dsl) pairs the same four views in colour and clay, from the bearings to the interior walkway. The [rift flight](docs/visual/planet-rift-flight.dsl) follows the flooded channel for 2.73 km and looks back under a storm cloud.

The [archipelago replay](docs/visual/planet-archipelago.dsl) shows detached rock from the shore, the cliff, above the island, underneath it and on its upper terrace. [Paired views](tests/test_planet_archipelago_e2e.py) check the same camera in colour and clay. Each island has a tapered bed, a thick central spine and an independent underside. The octaves that cut the perimeter also shape the exposed edge.

The [pinnacle replay](docs/visual/planet-pinnacle.dsl) compares the approach, reverse pass and foot of an isolated peak. A tilted divide links the summit to two uneven shoulders, with branching spurs on each flank. [Cross-sections](tests/test_terrain_cube.c) check the valleys between the ridges on two seeds.

On the Varied Homeworld map, press `G` to [inspect a natural core](docs/visual/planet-map-geology.dsl) at the pin or chart centre. The strip starts at the natural surface, island top or rock beneath the cave floor and follows the generated blocks down for 64 m. The [image check](tests/test_planet_map_geology_e2e.py) follows the depth marker and hardness graph across eight captures. The survey excludes player edits. The core can pass through air even where the map shows no cave layer.

Press `V` on the regional map to [inspect the terrain in 3D](docs/visual/planet-map-relief.dsl). Rotate the view to see behind a ridge or switch layers to find a cave floor. A dashed ring means the point is hidden or the selected layer has a gap. Click an exposed top to inspect it. Switch to the surface layer to select the ground under an island. The [image check](tests/test_planet_map_relief_e2e.py) follows the projected pins and contours in two window sizes.

The [regional map](docs/visual/planet-map.dsl) zooms smoothly between ten presets up to 131.1 km along a meridian. The [contour survey](docs/visual/planet-map-zoom.dsl) checks zoom around the pointer and the [field log](docs/visual/planet-field-log.dsl) checks saved observations and navigation. The [scope](docs/visual/planet-signals.dsl) detects generated monuments within the horizon. The [approach panel](docs/visual/planet-approach.dsl) reports hull clearance over the selected site. [Nine captures](tests/test_planet_map_e2e.py) check the pier waypoint, globe picks and navigation after a reload. The [layer replay](docs/visual/planet-map-layers.dsl) switches between the surface, floating rock and two cave levels. A temporary survey pin keeps the selected address through zoom and layer changes. The cave charts show water depth and open shafts. Wide screens also show an east-west section through the pin.

The [arch replay](docs/visual/planet-arch.dsl) visits both entrances, the vaulted passage and a side chamber. [The surface contract test](tests/test_surface_contract.c) compares the generated floor, ceiling and air along the route with the distant representation. A section containing only open space can be resolved for collision without allocating a block array.

The [monument replay](docs/visual/planet-monuments.dsl) approaches a 9.984 km ring, walks through a support and visits a 25.344 km viaduct and a suspended foundry. The [survey replay](docs/visual/planet-survey.dsl) returns to the same site and heading after a save and reload. The structure generator supplies the boxes for drawing, camera occlusion and player collision.

The [forest replay](docs/visual/planet-forest.dsl) starts at the generated spawn. It checks the walk toward a ring over 17 km away and a climb through a clearing. The [generation test](tests/test_cube_generation.c) covers a raised step, a low canopy and a usable path.

**Planetary horizon.** The [deep-ocean replay](docs/visual/planet-deep-ocean.dsl) exercises sparse water sections and reload. The remote terrain renderer expands its 32 km range with altitude. Homeworld air now follows the physical column in [the atmosphere model](docs/atmosphere-model.md).

The [arrival replay](docs/visual/planet-horizon-entry.dsl) checks that distant terrain appears in front of the player while the queue fills, then turns around and climbs through a change in local detail. The [tower replay](docs/visual/planet-orbit.dsl) walks across an orbital deck joint. The [relic tour](docs/visual/planet-relics.dsl) visits the buried machines, wreck and floating citadel.

**Homeworld ground and plants.** Four ground materials and sixteen collectible decorations now appear in varied terrain. The [gallery](docs/visual/homeworld-wildflowers.jpg) shows all twenty. The [replay](docs/visual/homeworld-wildflowers.dsl) checks daisy harvesting, undo and reload, then removes and restores eelgrass while preserving a full cell of water.

The [native tree replay](tests/scenes/cube_tree_generation.dsl) samples the ground beneath a Scots pine and checks that the scanner and the centre-screen pick agree on the tree. It also checks submerged moss and dry leaf litter. The [harvest replay](docs/visual/pine-bay-tree.dsl) uses the same seed and tree, then checks the stump after a return flight and a reload.

**Natural wood.** All six Homeworld tree species now have flared roots, tapered trunks and branches on an eighth-block grid. The [earlier Pine Bay comparison](docs/visual/pine-bay-tree.jpg) predates whole-crown removal. The [flight replay](tests/test_home_tree_wood_e2e.py) checks selection, movement, inventory, undo, redo and the saved cut. Nearby natural leaves have stepped silhouettes on the same grid and retain block-level edits. Medium and distant crowns share a layered outline. A trunk cut now clears the upper trunk, limbs and foliage owned by that tree in one undo step. Branch cuts remove a single log.

**Subvoxel gallery.** The [game captures](docs/visual/subvoxel-gallery.jpg) show a slender birch, a forked oak, a stone tunnel and a window on one platform. The [12-frame replay](tests/test_subvoxel_e2e.py) checks the trunk widths, open gaps and sunlight through the window at a cube corner, then revisits the gallery at a face edge. The [interaction replay](tests/test_subvoxel_interaction_e2e.py) targets glass through the window, removes the sill, walks through, carves a brick and cuts an oak. V32 saves the Homeworld gallery and removals.

**Six-face Homeworld horizon.** The [comparison](docs/visual/pine-bay-lod-far.jpg) pairs the previous view on the left with fixed terrain tiles on the right. The [remote terrain replay](tests/test_far_lod_e2e.py) checks independent range and detail, a distant edited bridge across save and load, a three-face corner and disposable cache recovery. The default range is now 2,048 chunks before the geometric horizon extension. Workers sample and mesh the remote tiles. The render thread publishes up to 96 replacements per frame with a 2 ms soft budget. `render.coverage.far_pending` tracks outstanding tiles. Distant samples preserve the first 32 layers of small caves and a separate deep interval for karst arches and chambers. The distant pass skips submerged aquifer water to avoid bright patches on the ocean. Trees use generated roots with simplified crowns on tiles up to 64 blocks wide.

**Live Homeworld handoff.** [Normal flight](docs/visual/pine-bay-lod-live.dsl) now uses a rolling 12-chunk window of exact geometry on varied terrain. A [regression](tests/test_live_lod_e2e.py) holds a completed upload, checks the return flight and crosses open water. It also changes local distance with the camera fixed. Main geometry, water and shadows share one choice per column. Three workers build exact backup columns and prepare one additional ring during flight. The main thread replays edits, copies neighbor data and uploads up to 24 columns per frame. Wait for `render.coverage.live_pending` and `render.coverage.far_pending` to reach zero before comparing views.

**Pine Bay adaptive voxel sample.** The [comparison](docs/visual/pine-bay-lod-sample.jpg) shows normal gameplay, the frozen reference, the adaptive view and the selected span. The [regression](tests/test_surface_lod_e2e.py) checks material IDs for the edited bridge and 120 pairs of low-flight frames. At the fixed camera only 30,771 of 507,273 visible samples used merged caps. Tree geometry and side walls stay at full resolution.

**Pine Bay voxel reference.** The [sample](docs/visual/pine-bay-lod-sample.dsl) captures the normal frame, a frozen 512×512 surface, depth, material, tree ownership and source chunks. The [normal and reference views](docs/visual/pine-bay-lod-reference.jpg) share a camera. The two reference frames matched pixel for pixel at 1280×720. The diagnostic pass uses simplified lighting and water. The reference remains a separate diagnostic view.

**Pine Bay flight and shoreline.** The [72-frame check](tests/test_lod_handoff_e2e.py) tracks three groups of trees and the far shore during the approach. The earlier [woodland](docs/visual/pine-bay-landscape.jpg) and [cliff](docs/visual/pine-bay-voxels.jpg) comparisons document the retired moving grids. The [skyline replay](tests/test_distant_terrain_e2e.py) samples the dry spit and channel below the rocks. The [return trip](docs/visual/pine-bay-revisit.dsl) waits for all target sections and both terrain queues before comparing geometry at the same camera.

**Pine Bay cloud flight.** The [comparison](docs/visual/pine-bay-cloud-flight.jpg) shows the previous sky on the left and the updated sky on the right. The [flight test](tests/test_cloud_flight_e2e.py) checks for a lingering white band in clear skies and horizontal stripes inside cumulus, then checks the view above the clouds and in rain.

**Varied Homeworld now draws distant terrain at every local view distance.** The [same-camera comparison](docs/visual/pine-bay-distance.jpg) shows the previous view on the left and the extended horizon on the right, looking inland, out to sea and along a cube face boundary. The [eight-capture test](tests/test_distant_terrain_e2e.py) checks that the far shore remains visible with the smallest local setting and after moving sideways.

**Clouds clear the Pine Bay headland in both replayed weather conditions.** The [comparison](docs/visual/pine-bay-clouds.jpg) shows the previous views on the left and the raised cloud layers on the right. The [altitude test](tests/test_cloud_altitude_e2e.sh) checks cloud clearance and visible sky beside the spire, along with the [fixed datum](docs/weather-simulation.md#cloud-altitude) across surface transitions.

**Pine Bay water reflects the coast and reveals the seabed through moving ripples.** The [original comparison](docs/visual/pine-bay-water.jpg) shows the earlier water on the left. The sixth frame of the current replay looks down from a headland to check the rock shelf, shallows and open sea together. The [replay](docs/visual/pine-bay-water.dsl) toggles a rock at the waterline so the [test](tests/test_water_surface_e2e.py) can check the reflection separately from the rock. Reflections fade to sky colour when the reflected object leaves the screen.

**Cracked rocks on the Homeworld coast.** The [replay](docs/visual/pine-bay-crag.dsl) removes the support under a natural rock, undoes the edit and revisits the shelf. The [test](tests/test_coastal_rock_e2e.py) checks detail changes, shadows, rain and a manual preview at the waterline and underwater. The [Pine Bay images](docs/visual/pine-bay-crag.jpg) show the earlier site. The rocks are decorative and have no collision or independent save data.

The [five-site comparison](docs/performance/crag-2026-12-15/README.md) passed the seam, repeated route and both coastal sites. The December 16 follow-up covers the corner only. The [windmill replay](docs/visual/pine-bay-windmill.dsl) and [fixed mesh comparisons](tests/test_micro_rock_e2e.py) still pass. See the [landscape plan](todo/12-natural-landscapes.md#v8-之后的优先级).

## Open blockers

| Scope | Finding | Next check |
| --- | --- | --- |
| Terrain continuity | The [older comparison](docs/visual/pine-bay-lod-identity.jpg) predates the live handoff. The December 16 [fixed camera and flight replays](tests/test_live_lod_e2e.py) passed, including a held upload. | Check thin shorelines and tree silhouettes beyond the exact window during rapid reversals. |
| Terrain detail | Both sites passed the [comparison with the previous build](docs/performance/landscape-2026-12-15/comparison.txt). CPU frame p95 and peak mesh estimates still exceeded [the budgets before stepped terrain](docs/performance/landscape-2026-12-15/original.txt). The coastal CPU difference fell within the original variation. | Check the remaining cost of exposed walls and repeat the high view GPU measurement. |
| Landmark expansion | The [December 16 corner follow-up](docs/performance/corner-2026-12-16/README.md) shows lower upload p95. CPU and GPU frame p95 regressed. All three runs settled within 300 frames. | Check settling on the remaining routes before increasing landmark density. |
| Cube streaming diagnostics | The map-based `stream audit` can report missing Homeworld chunks incorrectly. | Compare physical coverage and rendering from the same observation using the [streaming diagnostics](docs/debug-dsl.md#streaming). |

The [coast](docs/performance/landscape-2026-12-15/candidate/side/scene.dsl) and [high view](docs/performance/landscape-2026-12-15/candidate/high/scene.dsl) ran in hidden 1280×720 Wayland windows on a [Ryzen 9 7845HX](docs/performance/landscape-2026-12-15/environment) and [RTX 5060 Laptop GPU](docs/performance/landscape-2026-12-15/gpu.csv). Each build ran three times per site in [alternating order](docs/performance/landscape-2026-12-15/order). Values below are medians with the maximum minus minimum in parentheses, comparing the first stepped horizon with the woodland update. Mesh estimates exclude the terrain cache. Process peak RSS differences fell within baseline variation.

| Site and effective distance | CPU frame p95 in ms | GPU frame p95 in ms | Estimated mesh peak in MB |
| --- | --- | --- | --- |
| Coast, 10 | 4.042 (0.063) → 3.521 (0.008) | 1.598 (0.002) → 1.553 (0.007) | 49.32 (0) → 47.77 (0) |
| High, 12 | 4.408 (0.047) → 3.948 (0.293) | 2.263 (0.030) → 2.337 (0.169) | 58.71 (0) → 56.75 (0) |

## Developer tools

The [on-demand test](tests/test_debug_on_demand_e2e.sh) keeps a hidden session open across pauses, partial lines and a split command block. It checks frame and simulation counters, recovers from a failed assertion and verifies the requested exit code.

The [Debug View panel](docs/development.md#debug-view) and CLI share one hidden process. The [session test](tests/test_debug_view_e2e.py) checks that a pair keeps its camera and simulation tick while another client waits to switch scenes. It also checks parameter resets and shutdown. The [panel test](tests/debug_view_panel.cjs) checks single-pixel alignment at four viewport settings and recovery when the first comparison returns only the baseline.

The [shader replay](tests/test_shader_preview_e2e.py) uses one hidden process to edit local fragment shaders, reject invalid files, compare a visible colour change and switch back to the built-in programs.

A server started with `--shader-preview` can [reload local fragment shaders](docs/development.md#debug-view) for a single capture. The [panel checks](tests/debug_view_panel.cjs) cover a rejected edit and a later successful retry.

The [windowless simulation](docs/debug-dsl.md#running-the-simulation-without-a-window) uses the same executable and world updates as graphical play. Its [process test](tests/test_debug_simulate.sh) unsets both display variables and checks terrain waits, scripted input, rejected rendering commands, recovery and exit status. Rejected seed changes, invalid monument targets and failed loads stop the current script block. A new stdin block can inspect the world after a failed load. The process test also checks keyboard startup, pause, resume and the landing skip.

The [cube scheduler](src/world/chunks_cube.c) temporarily moves distant terrain behind queued collision sections near the player. The [queue test](tests/test_cube_generation.c) checks ordering as the focus moves, returns and runs out of nearby work.

The [scene runner](scripts/run-scene.sh) accepts `--simulate` for logic checks. Its [tests](tests/test_run_scene.py) check CPU worker limits, startup and shutdown records, and rejection of capture requests. The runner also checks the trace path and its first and last records. A trace I/O failure preserves any nonzero script status and otherwise sets status 1.

The [flight](docs/visual/planet-simulation-flight.dsl) and [ecology](docs/visual/planet-ecology-return.dsl) replays compare [every completed step](tests/test_simulation_parity.py) between windowless simulation and a hidden hardware window. The [negative controls](tests/test_simulation_parity_controls.py) check that the comparison catches damaged runs and divergent state. The [ecology check](tests/test_planet_ecology_return_e2e.py) verifies that walking resumes on the first active step and consumes one scripted input frame.

The [workflow comparison](docs/performance-comparison.md#replay-delivery-and-memory) reports delivery time and peak memory for matched replay pairs. Its [tests](tests/test_perf_compare.sh) reject missing runs, mismatched workloads and unverified comparisons.

The [terrain probe](tools/probe/README.md#landscape-survey-grids) reports the engine address and Cartesian position of each sampled column. Its [tests](tests/test_survey_sample.py) cover cube seams and reject reuse after the probe inputs change.

The [survey tool](tools/survey/README.md) ranks sites across seeds and cube faces, plans cameras, and saves a map and section for each selected site. The [offline audit](tests/test_survey_verify.py) checks probe positions, terrain layers and camera scripts against the sampled columns.

The [atlas workflow](tools/survey/README.md#实机摄影选片与出书) checks hardware captures against the survey, records a decision for each photograph and combines reviewed surveys into one offline HTML file. Its [packaging tests](tests/test_survey_book.py) use simulated inputs. They do not assess image quality.

Run `./dev jobs` for a [read-only overview](docs/development.md#queue-overview) of both queues. The [offline tests](tests/test_jobs.py) check partial results, the age of cached GPU readings and preservation of expired tickets.

The [CPU queue](docs/development.md#cpu-scheduling) assigns separate logical CPUs to foreground jobs across checkouts. The [budget tests](tests/test_cpu_budget.py) cover Linux pressure readings and cgroup limits. The [process tests](tests/test_cpu_queue_e2e.py) check CPU affinity, cancellation and independent GPU reservations with simulated resource limits.

The [GPU queue](docs/development.md#gpu-scheduling) coordinates foreground jobs across local checkouts. The [process tests](tests/test_gpu_queue_e2e.py) use real file locks and a simulated resource budget to check queue order, interruption and timeouts. They check that a waiting queue head can join the kernel lock waiters while status stays available.

The [Debug View queue tests](tests/test_view_gpu_queue.py) verify that startup and each request take separate GPU reservations, with one reservation covering both shots of a comparison. They also check that a client holding the server’s GPU lock can read status and gets an immediate error if it tries to capture. Status polling leaves the game idle and hides other jobs’ labels and paths.

Use the ring hall or canyon wall for local material passes. The [camera tests](tests/test_view_scenes.py) check which passes each camera can draw, and the [panel](tests/debug_view_panel.cjs) checks how switching views affects the selection.

Before comparing distant terrain, Debug View waits for deferred landscape shadows. The [renderer tests](tests/test_world_renderer.c) distinguish immediate and deferred refreshes from a current map. The [report test](tests/test_screenshot.c) checks the recorded state.

The [runtime documentation check](scripts/docs-probe.mjs) normally uses one game process for the ready line, field names and command replies. The [probe tests](tests/test_docs_probe.mjs) check failures, retries, batching and skipped displays.

The [developer CLI](docs/development.md#developer-cli) checks the shipped scene files offline. A hidden Wayland `volcano_menu` replay produced two capture pairs, a frame trace and a reproduction bundle.

The batch runner replayed `volcano_menu` by name and by path in separate directories. CLI tests cover retry selection, test recommendations, cube edge transport and read-only V32 edit comparisons.

The CLI suite checked cleanup protections in temporary directories and parsed all seven editor snippet defaults. Node exercised generated completions and hover text against a VS Code API stub.

On 2026-12-15 the [scene runner](docs/debug-dsl.md) replayed `volcano_menu` on Wayland with an extra assertion before its final exit. Both captures produced reports. The [performance comparator](docs/performance-comparison.md) passed the synthetic regression tests, including missing samples and zero baseline spread.

The [G4 checker](docs/development.md#performance) reproduced all three archived V8 decisions. Focused checks reproduced both windmill corner budget failures. These checks reused the archived samples.

The [fixed frame delay](docs/debug-dsl.md#source-layout-and-statements) preserved the next command’s frame in a paired replay. The pause persistence test and all twelve [windmill captures](docs/visual/pine-bay-windmill.dsl) passed on Wayland. Intentional assertion and timeout failures reported both operands. The stdin session accepted the next assertion after an error.

## Activation target

Homeworld uses `cube-grid/2` for new worlds, debug travel and V32 loads. Planets use `legacy-map/1`. The loader rejects legacy Homeworld headers and pre-V32 files. See the [version and capacity contract](docs/cube-contract.md) and [save transaction rules](docs/decisions/ADR-003-save-format-and-transactions.md).

## Verified

The following results apply to the revisions tested on 2026-12-13. Keep [visible and hidden measurements](docs/performance-comparison.md#window-modes) separate.

| Stage | Evidence and limits |
| --- | --- |
| Homeworld migration | [M6.4](docs/cube-migration-execution-plan.md#m64-run-the-final-migration-gate) verified G1–G3 and G5, including V30 restore, rollback, polar and cross-face replays. [P4](docs/performance/p4-2026-12-13/README.md) later passed G4 on visible-window medians. |
| V8 landscapes | [Gameplay replay](tests/test_homeworld_v8_e2e.sh) covered [three spawns](docs/visual/homeworld-v8-spawns.jpg), walking, face crossings and edit recovery in a fresh process. The [hidden G4 matrix](docs/performance/motion-2026-12-13/README.md#最终结果) passed. Seam settling took a median of 293 frames with a range width of 3 against a 300-frame limit. |
| Windmill integration | The [four-site follow-up](docs/performance/windmill-2026-12-13/README.md) passed the shore, seam and repeated route. The [later corner recheck](docs/performance/corner-2026-12-15/README.md) covers one site. |

## Not verified

The windmill follow-up did not repeat the entire V8 matrix. Full coverage cannot be inferred from local terrain readiness or from all admitted columns reaching target detail. The [mesh benchmark](docs/terrain-performance.md) runs separately from `make test`.
