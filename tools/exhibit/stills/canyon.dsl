# A local test of the generated rift lake. Position once and board the
# debug ship. The same camera looks along the gorge from each end.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
assert render.window_isolated
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
hud visible off
surface address 0 75292 130012 146 -1.749 0.17
wait frames 20
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
assert world.cube_cell == vec3(0,75292,130012) && player.position.y == 2145
cell inspect address 0 75292 130012 2037
assert cell.known && cell.water_volume == 255
cell inspect address 0 75292 130012 2038
assert cell.known && cell.block == "Air" && cell.water_volume == 0
ship begin
look -1.749 0.17
wait frames 45
# v1
screenshot
render debug clay
wait frames 8
assert !camera.inside_solid
render debug final

# Keep the sun and the weather phenomenon fixed. Only the cloud changes.
weather cloud cumulonimbus 1 36000
wait frames 300
assert weather.cloud_genus == "Cumulonimbus" && weather.cloud_bottom_y < player.position.y
weather inspect
# v3
screenshot
look -1.749 0
ship cruise 175
wait until ship.travelled >= 500 || ship.contacts > 0 || ship.waits > 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && ship.speed > 170 && !camera.inside_solid
assert !camera.inside_solid
wait until ship.travelled >= 1000 || ship.contacts > 0 || ship.waits > 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && ship.speed > 170 && !camera.inside_solid
assert !camera.inside_solid
wait until ship.travelled >= 1500 || ship.contacts > 0 || ship.waits > 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && ship.speed > 170 && !camera.inside_solid
# v6
screenshot
wait until ship.travelled >= 2000 || ship.contacts > 0 || ship.waits > 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && ship.speed > 170 && !camera.inside_solid
assert !camera.inside_solid
wait until ship.travelled + ship.braking_distance >= 2730 || ship.contacts > 0 || ship.waits > 0 timeout 1200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert world.cube_cell.x == 0 && world.cube_cell.y > 77730 && world.cube_cell.y < 77750
assert world.cube_cell.z > 130417 && world.cube_cell.z < 130432
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
cell inspect address 0 77732 130423 2037
assert cell.known && cell.water_volume == 255
cell inspect address 0 77732 130423 2038
assert cell.known && cell.block == "Air" && cell.water_volume == 0
assert !camera.inside_solid

# Look back at the walls just passed before lifting the cloud override.
look 1.3926 0.18
wait frames 30
# v9
screenshot
render debug clay
wait frames 8
assert !camera.inside_solid
render debug final
weather cloud clear
wait frames 300
assert ship.travelled >= 2730 && ship.travelled < 2745 && ship.contacts == 0 && ship.waits == 0
weather inspect
# v11
screenshot
exit 0
