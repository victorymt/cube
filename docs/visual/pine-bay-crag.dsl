# Pine Bay. Visit the natural shelf, leave the area and return to the same rock.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
assert render.window_isolated
hud debug off
hud visible off
view first
view distance 8
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 152662 130103 4 3.141593 -0.4
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport -27245.2188 85 1221.7144 3.141593 -0.4
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
wait until stream.cube.visual_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
teleport -27245.2188 93 1232.7144 3.141593 -0.56
wait frames 30
wait until stream.cube.visual_ready timeout 1800
screenshot
teleport -27245.2188 85 1221.7144 3.141593 -0.4
world time 0.32
wait frames 60
wait until stream.cube.visual_ready timeout 1800
screenshot
world time 0.45
render debug shadow
wait frames 30
screenshot
# Edit the rock's actual support through the local map, then check its cube cell.
cell inspect address 0 152662 130103 82
assert cell.known && cell.block == "Stone"
block set -27245 82 1217 Air
cell inspect address 0 152662 130103 82
assert cell.known && cell.block == "Air"
wait frames 31
screenshot
undo
cell inspect address 0 152662 130103 82
assert cell.known && cell.block == "Stone"
wait frames 30
screenshot
render debug final
weather force heavy-rain 0.9 36000
wait frames 100
screenshot
weather force clear 0 36000
world time 0.5
# Evict the shelf by crossing to open sea. The ocean floor is 1,949 m below datum.
surface address 0 131072 131072 2050 0 0
wait frames 20
wait until stream.surface_ready timeout 7200
wait until stream.cube.visual_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait until render.coverage.main_water_draws > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 7200
assert !water.eyes_submerged
screenshot
surface address 0 152662 130103 4 3.141593 -0.4
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport -27245.2188 85 1221.7144 3.141593 -0.4
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
wait until stream.cube.visual_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
# Move out to sea to check a shared mesh straddling the waterline.
teleport -27242.2188 82 1225.7144 0 -0.45
wait frames 30
wait until stream.cube.visual_ready timeout 1800
screenshot
render rock lod final -27243.7188 79.5 1230.2144 3 1
wait frames 31
screenshot
teleport -27242.2188 78 1225.7144 0 0.22
wait frames 30
wait until stream.cube.visual_ready timeout 1800
screenshot
render rock off
screenshot
exit 0
