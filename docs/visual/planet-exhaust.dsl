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
fly on
weather cloud cumulus 0.55 36000
teleport 321659.5 5099.06 172755.8 0.782899 0.48
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
ship begin
wait frames 32
ship cruise 148
wait frames 480
repeat 11 {
    wait frames 20
    screenshot
}
assert ship.speed > 147 && ship.waits == 0 && ship.contacts == 0
view third
look delta 0 -0.5
wait frames 60
screenshot
ship exhaust 0.0001
wait frames 45
screenshot
ship exhaust 1
wait frames 45
screenshot
assert !camera.inside_solid && ship.waits == 0 && ship.contacts == 0
exit 0
