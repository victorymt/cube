terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.46
fly on
# Look up the inlet from the tidal flat.
surface address 0 18214 251980 10 -1.895 0.06
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 16
assert !camera.inside_solid
screenshot
cell inspect address 0 18246 251980 80
wait until cell.known timeout 2400
assert cell.water_volume == 255
cell inspect address 0 18246 251980 81
assert cell.known && cell.block == "Air"
cell inspect address 0 18246 251980 103
assert cell.known && cell.block == "Air"
cell inspect address 0 18246 251980 104
assert cell.known && cell.block == "Sandstone"
# Settle on the shelf under the headland, facing back out to sea.
surface address 0 18280 251980 -258 1.29 0.09
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
cell inspect address 0 18280 251980 81
wait until cell.known timeout 2400
assert cell.block == "Dolomite"
fly off
wait frames 72
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
assert player.position.y >= 82 && player.position.y < 82.1
assert !water.feet_submerged && !camera.inside_solid
exit 0
