# Approach the +X / +Z boundary from both faces under thrust.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
world time 0.4
fly on
surface address 0 128 131072 760 1.570796 0
assert world.cube_cell == vec3(0,128,131072)
wait until stream.surface_ready && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
ship begin
wait frames 25
screenshot
ship cruise 120
wait until world.cube_cell.y < 24 timeout 160
assert world.cube_cell.x == 0
screenshot
wait until world.cube_cell.x == 4 timeout 60
assert world.cube_cell.y > 262137
screenshot
repeat 6 {
    wait frames 35
    assert world.cube_cell.x == 4 && !camera.inside_solid
    assert ship.contacts == 0 && ship.waits == 0
    assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
    screenshot
}
ship brake
wait until ship.speed == 0 timeout 600
assert world.cube_cell.x == 4 && world.cube_cell.y < 261600
look -1.570796 0
wait frames 8
screenshot
ship cruise 120
wait until world.cube_cell.y > 262118 timeout 900
assert world.cube_cell.x == 4 && !camera.inside_solid
screenshot
wait until world.cube_cell.x == 0 timeout 60
assert world.cube_cell.y < 6 && ship.speed > 119
screenshot
ship brake
wait until ship.speed == 0 timeout 500
assert world.cube_cell.x == 0 && world.cube_cell.y > 180
assert ship.waits == 0 && ship.contacts == 0 && ship.travelled > 1000
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
wait until stream.surface_ready && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
screenshot
exit 0
