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
teleport 335878 79300 183404.09375 0 -1.45
wait frames 45
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 9000
wait frames 28
photo on
photo fov 100
wait frames 45
repeat 126 {
    photo move 0 1640 0
    wait frames 1
    screenshot
}
exit 0
