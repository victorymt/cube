# One ship, one flight from the forest through the mountains and ring to orbit and home.
# At stationary viewpoints a second capture checks the same geometry in clay mode.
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
wait frames 30
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 60
assert !camera.inside_solid && player.velocity.y == 0
assert !water.feet_submerged && !water.eyes_submerged
assert world.monument_kind == "ring" && world.monument_local.z < -17000
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
let home = player.position
let startPoint = world.monument_local
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
# a1
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
assert !camera.inside_solid
render debug final
wait frames 4
input 1 0 0 0 120
wait until player.input_frames == 0 || camera.inside_solid timeout 320
assert !camera.inside_solid
assert world.monument_local.z > startPoint.z + 7
let ground = player.position.y
assert !camera.inside_solid
ui key 0
look -2.93996 -0.34
wait frames 12
render pick 1920 1080
assert !camera.inside_solid
mouse right
wait frames 15
# a5
screenshot
assert ship.docked
mouse right
wait frames 12
assert ship.driving && !ship.docked
look 0.725232 0.12
view third
ship cruise 0
ship input 0 0 1 160
wait frames 90
# a6
screenshot
wait frames 72
ship brake
wait until ship.speed == 0 timeout 500
teleport 310341.218750 168.435486 166405.843750 -2.939960 -0.340000
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
wait frames 24
assert ship.driving
# a84
screenshot
exit 0
