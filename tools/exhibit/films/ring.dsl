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
surface monument ring 0 -1700 2050 -10800 0 4350 0
wait frames 35
wait until stream.surface_ready && stream.cube.available && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 9600
wait frames 20
photo on
photo fov 70
wait frames 16
repeat 114 {
    photo move 20 12 25
    wait frames 1
    screenshot
}
exit 0
