terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.435
fly on
surface monument ring 0 -1800 4800 737 -2380 4930 1060
wait frames 36
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 36
repeat 6 {
    assert render.coverage.far_missing == 0 && !camera.inside_solid
    screenshot
    wait frames 100
}
# Look back along the trajectory from just inside the arch.
surface monument ring 0 -2520 4750 0 -2700 4820 410
wait frames 35
wait until render.coverage.far_pending == 0 timeout 7200
repeat 3 {
    screenshot
    wait frames 68
}
# Further out, the near rim masks the convoy as it moves through the opening.
surface monument ring 0 -8000 4590 -500 -2650 4800 0
wait frames 25
wait until render.coverage.far_pending == 0 timeout 7200
repeat 3 {
    assert !camera.inside_solid
    screenshot
    wait frames 250
}
exit 0
