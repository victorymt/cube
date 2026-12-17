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
teleport 310332.5 214 166402.5 0.725232 0.24
wait frames 16
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
# The outgoing cloud field can outlast terrain streaming after forcing clear.
wait until weather.cloud_layers == 0 && render.cloud_layers == 0 timeout 1800
screenshot
look -2.416361 0.24
wait frames 120
screenshot
look 0.725232 0.52
wait frames 80
screenshot
weather cloud cumulus 0.72 36000
wait frames 210
assert weather.cloud_layers == 1 && render.cloud_layers == 1
screenshot
teleport 310332.5 2110 166402.5 0.725232 0.04
wait frames 60
screenshot
teleport 310332.5 4040 166402.5 0.725232 -0.36
wait frames 90
screenshot
weather cloud clear
weather force heavy-rain 0.9 36000
teleport 310332.5 214 166402.5 0.725232 0.52
wait frames 240
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
exit 0
