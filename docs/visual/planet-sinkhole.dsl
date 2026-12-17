# Start above the underground lake, ascend through the open sinkhole,
# brake inside the upper gallery, then descend through the same throat.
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
hud visible off
surface address 0 253521 224509 -1110 2.8 .18
wait frames 16
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
wait frames 12
cell inspect address 0 253521 224509 -198
assert cell.known && cell.water_volume == 255
cell inspect address 0 253521 224509 -197
assert cell.known && cell.water_volume == 0 && cell.block == "Air"
assert !water.eyes_submerged && !camera.inside_solid
screenshot
ship begin
view third
wait frames 16
screenshot
# Stop by predicted radial height. Frame duration varies with streaming.
ship input 0 0 1 540
repeat 6 {
    wait frames 52
    assert !camera.inside_solid && ship.contacts == 0 && ship.waits == 0
    assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
    screenshot
}
wait until player.position.y + ship.braking_distance >= 173 timeout 300
ship brake
wait until !ship.braking && ship.speed == 0 timeout 420
assert player.position.y > 170 && player.position.y < 179
screenshot
ship input 0 0 -1 540
wait until player.position.y - ship.braking_distance <= -171 timeout 900
ship brake
wait until !ship.braking && ship.speed == 0 timeout 420
assert !camera.inside_solid && ship.contacts == 0 && ship.waits == 0
assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
assert player.position.y < -168 && player.position.y > -177
assert ship.travelled > 680 && ship.travelled < 705
screenshot
exit 0
