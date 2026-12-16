terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
world time 0.4
fly on
surface address 2 99468 191833 6240 -1.82488 -0.5
wait frames 50
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
wait until stream.surface_ready && render.coverage.live_pending == 0 timeout 7200
ship begin
wait frames 32
screenshot
ship cruise 174
stream profile
wait until perf.report_written timeout 3600
screenshot
assert ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid
assert ship.speed > 173 && ship.travelled > 1720
exit 0
