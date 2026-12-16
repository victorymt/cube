# Snowpeak Lake. Clear noon, morning, heavy rain and a short local view.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 12
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 2 3945 3945 46 0 0.05
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
landform inspect
assert landform.kind == "lake" && landform.has_water && landform.water_level >= 156 && landform.water_level < 157
screenshot
world time 0.385
wait frames 145
screenshot
weather force heavy-rain 0.76 36000
world time 0.48
wait frames 180
screenshot

# Rise above the same rain deck, then return to the original framing.
surface address 2 3945 3945 107 0 -0.38
wait frames 150
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
screenshot
surface address 2 3945 3945 46 0 0.05
weather force clear 0 36000
world time 0.5
wait frames 260
view distance 3
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
screenshot

# Settle under gravity on the western shore, then below the rock face.
view distance 12
surface address 2 3785 3919 5 -1.21 0.16
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
fly off
wait frames 75
wait until player.velocity.y == 0 && stream.surface_ready timeout 2400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 2400
assert player.position.y >= 163 && player.position.y <= 165
screenshot
fly on
surface address 2 3935 3873 5 0.28 0.29
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
fly off
wait frames 75
wait until player.velocity.y == 0 && stream.surface_ready timeout 2400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 2400
screenshot

# Real summit with a view back across the two arms of the lake.
fly on
surface address 2 3811 3764 4 2.92 -0.65
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
fly off
wait frames 75
wait until player.velocity.y == 0 && stream.surface_ready timeout 2400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 2400
assert player.position.y > 237.9 && player.position.y < 238.1
screenshot

# Overlook, followed by a piloted climb from above the lake.
fly on
surface address 2 3945 3945 143 0 -0.54
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
screenshot
surface address 2 3945 3945 54 -0.32 -0.16
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
ship begin
assert ship.driving
let start_y = player.position.y
ship input 0 0 1 76
wait until player.position.y >= start_y + 43 timeout 420
assert ship.driving
screenshot
exit 0
