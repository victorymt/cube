# Fly along the top of a natural detached shelf. The offset is relative to
# the ground below it. Sample a continuous burst after reaching cruise speed.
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
hud visible off
surface address 0 253291 224888 2660 0 0
wait frames 20
wait until stream.surface_ready && stream.cube.available timeout 7200
ship begin
view first
look 0 0
render debug clay
wait frames 24
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
assert !camera.inside_solid && ship.speed == 0
screenshot
ship cruise 160
# The exact radius starts shrinking just above 40 m/s. Inspect this
# boundary before the pilot can outrun the initially prepared terrain.
wait until ship.speed > 38 || ship.contacts > 0 || ship.waits > 0 timeout 400
repeat 8 {
    screenshot
}
wait until ship.travelled > 410 || ship.contacts > 0 || ship.waits > 0 timeout 1000
assert ship.contacts == 0 && ship.waits == 0 && ship.speed > 159
repeat 24 {
    screenshot
}
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1000
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 10500
screenshot
exit 0
