# Isolated vertical flight. Contrast the same ridge with and without clouds,
# climb through a dense cell, stop above it and descend through the moving deck.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
hud visible off
weather force clear 0 36000
world time 0.50
fly on
teleport 310332.5 380 166402.5 0.725232 -0.08
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
ship begin
view third
look 0.725232 -0.08
wait frames 20
screenshot
weather cloud cumulus 0.97 36000
wait frames 210
weather inspect
screenshot
ship cruise 0
ship input 0 0 1 600
wait until player.position.y > 1150 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
ship input 0 0 1 600
wait until player.position.y > 1750 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until player.position.y > 2250 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until player.position.y > 2550 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until player.position.y > 2750 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
ship input 0 0 1 600
wait until player.position.y > 3150 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until player.position.y > 3550 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
ship input 0 0 1 600
wait until player.position.y > 4150 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until player.position.y > 5000 || ship.contacts > 0 || ship.waits > 0 timeout 1800
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1800
look 0.725232 -0.7
wait frames 12
screenshot
weather cloud clear
wait frames 220
screenshot
weather cloud cumulus 0.97 36000
look 0.725232 -0.08
wait frames 210
ship cruise 0
ship input 0 0 -1 600
wait until player.position.y < 4200 || ship.contacts > 0 || ship.waits > 0 timeout 900
ship input 0 0 -1 600
wait until player.position.y < 3180 || ship.contacts > 0 || ship.waits > 0 timeout 1800
screenshot
ship input 0 0 -1 600
wait until player.position.y < 2570 || ship.contacts > 0 || ship.waits > 0 timeout 1800
screenshot
wait until player.position.y < 2280 || ship.contacts > 0 || ship.waits > 0 timeout 1800
screenshot
wait until player.position.y < 520 + ship.braking_distance || ship.contacts > 0 || ship.waits > 0 timeout 1800
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
assert player.position.y > 380 && player.position.y < 620
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
exit 0
