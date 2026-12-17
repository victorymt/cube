# Ring 0, left support. Each pair shows the same view in colour and clay.
# Run python3 tests/test_planet_modules_e2e.py for a labelled contact sheet.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
weather force clear 0 36000
world time 0.44
hud debug off
hud visible off
fly on

# 01  Support pylons and bearing forks
surface monument ring 0 -3730 585 -2240 -3120 650 -170
wait frames 24
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_kind == "ring" && world.monument_span == 9984
let site = world.monument_key
assert world.monument_local.y > 584 && world.monument_local.y < 586
assert !camera.hud_visible && !camera.inside_solid && render.coverage.monument_missing == 0 && render.coverage.monument_parts > 0
screenshot
wait frames 3
render debug clay
wait frames 8
screenshot
wait frames 3
render debug final

# 02  Interior hall, crossbeams and pier lights
surface monument ring 0 -3130 11 -868 -3110 13 -690
wait frames 24
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_key == site && world.monument_local.z > -869 && world.monument_local.z < -867
assert !camera.hud_visible && !camera.inside_solid && render.coverage.monument_missing == 0 && render.coverage.monument_walk > 0
screenshot
wait frames 3
render debug clay
wait frames 8
screenshot
wait frames 3
render debug final

# 03  Approach walkway. Drop onto the deck and walk along the marked lane.
surface monument ring 0 -3120 4 -998 -3120 7 -447
wait frames 24
wait until stream.surface_ready && !ecology.catchup_pending && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
fly off
wait frames 90
assert player.velocity.y == 0 && world.monument_local.y > -0.05 && world.monument_local.y < 0.05
let start_z = world.monument_local.z
input 1 0 0 1 160
wait until player.input_frames == 0 timeout 300
# Let the sprint FOV and stride roll settle before comparing the two modes.
wait frames 100
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_key == site && world.monument_local.z > start_z + 10
assert world.monument_local.y > -0.05 && world.monument_local.y < 0.05
assert !camera.hud_visible && !camera.inside_solid && render.coverage.monument_missing == 0 && render.coverage.monument_walk > 0
screenshot
wait frames 3
render debug clay
wait frames 8
screenshot
wait frames 3
render debug final

# 04  Armoured handrail with an amber strip below the cap
fly on
surface monument ring 0 -3181 1 -742 -3174 1.6 -739
wait frames 24
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_key == site && world.monument_local.x > -3182 && world.monument_local.x < -3180
assert !camera.hud_visible && !camera.inside_solid && render.coverage.monument_missing == 0 && render.coverage.monument_walk > 0
screenshot
wait frames 3
render debug clay
wait frames 8
screenshot
wait frames 3
exit 0
