terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.42
fly on
surface monuments
assert world.monument_count == 19
surface monument ring 0 -1700 2050 -10800 0 4350 0
wait frames 16
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
assert world.monument_kind == "ring" && world.monument_span > 9000
assert world.monument_local.z > -10801 && world.monument_local.z < -10799
assert !camera.inside_solid && render.coverage.far_missing == 0
let key = world.monument_key
let height = world.monument_datum
let bearing = player.yaw
let elevation = player.pitch
screenshot
save
surface monument viaduct 0 1200 4000 -14320 0 500 0
wait frames 16
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
assert world.monument_kind == "viaduct" && world.monument_key != key
assert !camera.inside_solid && render.coverage.far_missing == 0
screenshot
load
wait frames 16
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
assert world.monument_key == key && world.monument_datum == height
assert player.yaw > bearing - 0.0001 && player.yaw < bearing + 0.0001
assert player.pitch > elevation - 0.0001 && player.pitch < elevation + 0.0001
assert world.monument_local.z > -10801 && world.monument_local.z < -10799
assert !camera.inside_solid && render.coverage.far_missing == 0
screenshot
exit 0
