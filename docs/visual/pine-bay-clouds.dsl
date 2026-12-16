# Tidal shelf below a fault scarp, then a lookout above the shore.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
assert render.window_isolated
hud debug off
view first
view distance 3
weather damage off
weather force clear 0 36000
world time 0.5
fly on
weather cloud cumulus 0.80 36000
surface address 0 17514 251000 12 -2.5 0.27
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 180
weather inspect
screenshot
surface address 0 17514 251000 196 -2.5 0.36
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait frames 120
weather inspect
screenshot
weather cloud clear
weather force heavy-rain 0.9 36000
wait frames 240
weather inspect
screenshot
surface address 0 17514 251000 12 -2.5 0.27
wait frames 120
weather inspect
screenshot
exit 0
