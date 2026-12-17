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
teleport -125241.734375 2450 -77300 3.141593 0.248
wait frames 45
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 9000
wait frames 28
photo on
photo fov 76
wait frames 45
repeat 120 {
    photo move -5.8 1.35 8.0
    wait frames 1
    screenshot
}
exit 0
