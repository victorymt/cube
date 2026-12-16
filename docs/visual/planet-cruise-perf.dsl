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
surface address 0 255089 227869 282 -0.842 0
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 32
ship begin
view third
wait frames 15
ship cruise 150
stream profile
wait until perf.report_written timeout 3600
assert ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid
screenshot
exit 0
