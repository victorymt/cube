terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
surface monument ring 0 -3540 780 -2830 -3050 1440 0
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
ship begin
view third
look 0 -0.85
wait frames 6
screenshot
ship cruise 0
repeat 6 {
    ship input 0 0 1 600
    wait until ship.input_frames == 0 timeout 680
    assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
    screenshot
}
assert player.position.y > 34000 && stream.cube.admitted == 0
look 0 -1.45
view first
repeat 3 {
    repeat 3 {
        ship input 0 0 1 600
        wait until ship.input_frames == 0 timeout 680
        assert world.dimension == "home" && !camera.inside_solid
    }
    screenshot
}
ship brake
wait until !ship.braking timeout 900
assert ship.speed == 0 && player.position.y > 285000 && player.position.y < 380000
wait until render.coverage.far_pending == 0 timeout 3600
screenshot
ship cruise 0
repeat 4 {
    repeat 2 {
        ship input 0 0 -1 600
        wait until ship.input_frames == 0 timeout 680
    }
    assert player.position.y > 50000 && !camera.inside_solid
    screenshot
}
repeat 11 {
    ship input 0 0 -1 600
    wait until ship.input_frames == 0 || player.position.y < 4500 timeout 680
}
ship brake
wait until !ship.braking timeout 900
assert ship.speed == 0 && player.position.y < 4500 && player.position.y > 3000
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
view third
look 0 -0.85
wait until stream.surface_ready && stream.cube.ready > 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
screenshot
exit 0
