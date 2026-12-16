terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
world time 0.41
fly on
surface address 2 117760 124416 65 0.5 -0.5
wait frames 32
wait until stream.surface_ready && stream.cube.available timeout 7200
cell inspect address 2 117760 124416 149
wait until cell.known timeout 2400
assert cell.block == "Ice" && cell.water_volume == 0
cell inspect address 2 117760 124416 148
assert cell.known && cell.water_volume == 255
fly off
wait frames 72
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert player.position.y >= 150 && player.position.y < 150.1 && !water.feet_submerged
screenshot
input 1 0 0 0 180
wait until player.input_frames == 0 timeout 360
assert player.position.y >= 150 && player.position.y < 150.1 && !camera.inside_solid
screenshot
wait frames 60
render pick 607 597
assert render.pick.hit && render.pick.block == "Ice" && render.pick.address.radial == 149
assert render.pick.distance > 1.74 && render.pick.distance < 1.78
screenshot
render debug albedo
wait frames 12
screenshot
render debug normal
wait frames 12
screenshot
render debug shadow
wait frames 12
screenshot
render debug final
look delta 0.17 -0.22
wait frames 32
screenshot
look delta -0.65 -0.5
wait frames 18
screenshot
exit 0
