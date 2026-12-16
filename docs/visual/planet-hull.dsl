terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
surface monument ring 0 -3120 8 -741 -3250 8 -741
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 32
view third
ship begin
wait frames 18
screenshot
ship input 1 0 0 175
wait frames 45
assert world.monument_local.x < -3124 && !camera.inside_solid
screenshot
wait frames 115
assert world.monument_local.x < -3151 && world.monument_local.x > -3153
assert player.velocity.x == 0 && player.velocity.z == 0 && !camera.inside_solid
screenshot
ship input -1 0 0 48
wait frames 80
assert world.monument_local.x > -3145
screenshot
ship input 0 0 -1 144
wait frames 152
assert world.monument_local.y >= 0 && world.monument_local.y < 0.15
assert player.velocity.y == 0 && !camera.inside_solid
screenshot
ship input 0 0 1 78
wait frames 78
assert world.monument_local.y > 14 && !camera.inside_solid
screenshot
exit 0
