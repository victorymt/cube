terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
hud visible off
weather force clear 0 36000
weather cloud cumulus 0.55 36000
world time 0.4
fly on
teleport 336623.031250 1242.285400 183695.796875 0.861463 0.023248
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
ship begin
ship cruise 0
wait frames 40
assert ship.contacts == 0 && ship.waits == 0 && world.monument_local.y > 5 && world.monument_local.y < 18
ship cruise 0
ship input 0 0 -0.06 180
wait until ship.contacts > 0 || ship.input_frames == 0 timeout 270
ship brake
wait until !ship.braking && ship.speed == 0 timeout 180
look monument ring 0 -3120 14 -440
wait frames 18
assert !camera.inside_solid
assert world.monument_local.y >= 0 && world.monument_local.y < 0.12
assert ship.contacts == 1 && ship.waits == 0
ship exit
wait frames 22
assert !camera.inside_solid
assert ship.docked && !ship.driving && !camera.inside_solid
assert target.block == "Spaceship"
input -1 0 0 0 175
wait until player.input_frames == 0 timeout 280
wait frames 16
assert ship.dock_distance > 12 && !camera.inside_solid
assert !camera.inside_solid
look monument ring 0 -3120 14 -1010
wait frames 28
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
assert !camera.inside_solid
render debug final
wait frames 4
look monument ring 0 -3120 0 -741
input 1 0 0 0 200
wait until ship.dock_distance < 4 || player.input_frames == 0 timeout 260
input scripted
wait frames 14
assert ship.dock_distance < 5 && target.block == "Spaceship"
photo on
photo fov 90
wait frames 20
assert camera.photo && !camera.inside_solid
# a54
screenshot
photo off
wait until !camera.returning timeout 7200
assert ship.dock_distance < 5 && target.block == "Spaceship"
exit 0
