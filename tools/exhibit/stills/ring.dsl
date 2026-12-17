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
# m1
screenshot
wait frames 3
render debug clay
wait frames 8
assert !camera.inside_solid
wait frames 3
render debug final

# 02  Interior hall, crossbeams and pier lights
surface monument ring 0 -3130 11 -868 -3110 13 -690
wait frames 24
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_key == site && world.monument_local.z > -869 && world.monument_local.z < -867
assert !camera.hud_visible && !camera.inside_solid && render.coverage.monument_missing == 0 && render.coverage.monument_walk > 0
# m3
screenshot
exit 0
