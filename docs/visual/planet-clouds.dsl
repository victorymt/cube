terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.5
fly on
teleport 310332.5 214 166402.5 0.725232 0.25
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid
screenshot
weather cloud cumulus 0.72 36000
wait frames 210
weather inspect
screenshot
teleport 310332.5 2110 166402.5 0.725232 0.04
wait frames 60
screenshot
teleport 310332.5 4040 166402.5 0.725232 -0.36
wait frames 60
screenshot
teleport 310332.5 5950 166402.5 0.725232 -0.21
wait frames 90
screenshot
world time 0.27
wait frames 120
screenshot
world time 0.50
weather cloud altocumulus 0.85 36000
wait frames 180
screenshot
teleport 310332.5 26000 166402.5 0.725232 -0.94
wait frames 60
screenshot
teleport 310332.5 180000 166402.5 0.725232 -1.38
wait frames 60
wait until render.coverage.far_pending == 0 timeout 7200
screenshot
weather cloud clear
weather force heavy-rain 0.9 36000
teleport 310332.5 214 166402.5 0.725232 0.25
wait frames 240
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0
weather inspect
screenshot
exit 0
