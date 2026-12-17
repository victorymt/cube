terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.405
fly on
hud visible off
surface address 0 75292 130012 146 -1.749 0.12
wait frames 35
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 9600
wait frames 20
ship begin
view first
look -1.749 0.12
ship cruise 175
wait until ship.travelled > 240 || ship.contacts > 0 timeout 900
repeat 138 {
    screenshot
    wait frames 3
}
assert ship.contacts == 0 && ship.waits == 0
exit 0
