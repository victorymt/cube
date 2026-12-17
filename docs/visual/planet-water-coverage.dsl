# Four moving frames between the limestone piers, looking over the cave lake.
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
surface address 0 252439 224599 61 -1.17 -0.39
wait frames 45
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 9000
wait frames 28
photo on
photo fov 84
wait frames 45
repeat 4 {
    photo move -0.49 -0.05 0.91
    wait frames 1
    screenshot
}
exit 0
