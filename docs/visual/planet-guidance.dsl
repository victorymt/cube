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
surface address 0 255089 227869 1400 0 0
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
# Put the pin on the same meridian, using this flight's actual map coordinates.
let origin = player.position
marker add ${origin.x} ${origin.z + 1450} amber North Gate
marker target 1
assert !ship.nav.active
ship begin
look 1.570796 0
wait frames 4
assert ship.nav.active && ship.nav.bearing_valid && !ship.nav.brake
assert ship.nav.distance > 1449 && ship.nav.distance < 1451
assert ship.nav.turn > 89 && ship.nav.turn < 91 && ship.nav.eta == 0
screenshot
look 0 0
ship cruise 150
wait until ship.speed > 149 timeout 480
assert ship.nav.turn > -1 && ship.nav.turn < 1
assert ship.nav.closing > 135 && ship.nav.closing < 151
assert ship.nav.eta > 6 && ship.nav.eta < 10
screenshot
wait until ship.nav.brake timeout 900
assert ship.nav.distance < 315 && ship.nav.distance > 250
screenshot
ship brake
wait until !ship.braking timeout 480
assert ship.speed == 0 && ship.nav.eta == 0 && !ship.nav.brake
assert ship.nav.distance < 90 && !camera.inside_solid
ship cruise 60
wait until ship.nav.overhead timeout 240
assert !ship.nav.bearing_valid && ship.nav.eta == 0
screenshot
wait until ship.nav.distance > 50 timeout 240
assert ship.nav.closing < -50 && ship.nav.eta == 0 && !ship.nav.brake
assert ship.contacts == 0 && ship.waits == 0
screenshot
marker target none
ship brake
wait until !ship.braking timeout 480
assert !ship.nav.active && ship.nav.distance == 0
screenshot
exit 0
