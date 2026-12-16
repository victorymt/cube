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
ui key 0
look 0.5 -0.36
wait frames 12
screenshot
mouse right
wait frames 12
screenshot
assert ship.docked && !ship.driving
assert target.block == "Spaceship"
ship enter
wait frames 15
assert ship.driving && !ship.docked
ship exit
wait frames 25
assert ship.docked && !ship.driving && !camera.inside_solid
render pick 640 360
assert render.pick.block == "Spaceship"
screenshot
mouse right
wait frames 18
assert ship.driving && !ship.docked
view third
ship input 0 0 1 80
wait frames 90
screenshot
exit 0
