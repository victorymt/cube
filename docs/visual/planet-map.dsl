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
wait until stream.surface_ready && render.coverage.far_pending == 0 timeout 7200
wait frames 30
# Touchdown on the first pier, captured in planet-expedition.dsl (frame 40).
marker add 336623.0625 183695.8125 amber Ring Pier
marker target 1
marker list
wait frames 40
screenshot
map
wait frames 50
screenshot
map zoom 7
wait frames 50
screenshot
map zoom 9
wait frames 50
screenshot
map zoom 10
wait frames 50
screenshot
# 1280 x 720. Pick the raised amber pin, then pick it again at globe center.
ui click 963 181
wait frames 20
marker list
map zoom 2
wait frames 30
screenshot
ui click 954 195
wait frames 20
marker list
screenshot
map
wait frames 40
save
load
wait until game.screen == "playing" && stream.surface_ready timeout 7200
marker list
map
map zoom 9
wait frames 50
screenshot
map
wait frames 50
screenshot
exit 0
