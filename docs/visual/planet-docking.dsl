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
ship exit
assert ship.driving && !ship.docked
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
view first
ship exit
wait frames 12
screenshot
assert !ship.driving && ship.docked && ship.dock_distance > 2.85 && ship.dock_distance < 4.6
assert !camera.inside_solid
render pick 640 360
assert render.pick.block == "Spaceship" && target.block == "Spaceship"
save
mouse right
wait frames 6
assert ship.driving && !ship.docked
load
wait frames 18
wait until stream.surface_ready && stream.cube.available timeout 3600
assert ship.docked && !ship.driving && !camera.inside_solid
screenshot
input -1 0 0 0 24
wait until player.input_frames == 0 timeout 200
wait frames 8
screenshot
assert !camera.inside_solid
mouse right
wait frames 12
screenshot
assert ship.driving && !ship.docked
view third
ship input 0 0 1 78
wait frames 78
assert world.monument_local.y > 14 && !camera.inside_solid
screenshot
ship brake
wait until ship.speed == 0 timeout 240
let total = ship.travelled
save
ship input 0 0 -1 18
wait frames 20
load
wait frames 36
wait until stream.surface_ready timeout 3600
assert ship.driving && !ship.docked && !camera.inside_solid
assert ship.travelled >= total
screenshot
exit 0
