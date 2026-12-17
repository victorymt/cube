# Capture the first complete terrain at spawn, after a jump and after loading.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
screenshot
input 1 0 0 0 12
wait until render.coverage.far_published > 0 timeout 7200
assert render.coverage.far_missing == 0 && render.coverage.far_pending > 0
screenshot
wait until player.input_frames == 0 timeout 180
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
surface address 0 255089 227869 1400 0 0
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
ship begin
look 0 0
assert ship.loadout == "explorer" && ship.mass_kg == 12000
save
ship input 1 0 0 60
wait until ship.input_frames == 0 timeout 180
assert ship.speed > 26 && ship.speed < 31
screenshot
photo on
wait frames 3
screenshot
wait until render.coverage.far_published > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
screenshot
photo off
wait until !camera.returning timeout 7200
load
wait frames 1
screenshot
wait until render.coverage.far_published > 0 timeout 7200
assert render.coverage.far_missing == 0 && render.coverage.far_pending > 0
screenshot
wait until render.coverage.far_published > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
screenshot
exit 0
