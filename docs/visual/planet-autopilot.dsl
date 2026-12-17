# Homeworld marker flight, disengage, take over and stop above the pin.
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
wait until stream.surface_ready && stream.cube.available && render.coverage.far_published > 0 timeout 7200
let origin = player.position
marker add ${origin.x} ${origin.z + 850} amber North Gate
marker target 1
ship begin
look 1.570796 0
let departureFuel = ship.fuel
# Tab releases the pointer. Ship shortcuts cannot steal it from the UI.
ui key tab
wait frames 2
ui key g
wait frames 2
assert !ship.autopilot.active
ui key tab
wait frames 2
ui key g
wait frames 4
assert ship.autopilot.active && ship.mode == "WAYPOINT"
wait until ship.nav.closing > 30 timeout 1600
assert ship.nav.distance < 850 && ship.fuel < departureFuel
ui key g
wait frames 2
assert !ship.autopilot.active && ship.braking
wait until ship.speed == 0 timeout 400
ship autopilot on
wait until ship.nav.closing > 20 timeout 400
ship autopilot off
wait until ship.speed == 0 timeout 400
ship autopilot on
wait until ship.nav.closing > 20 timeout 400
ship input 0 1 0 12
wait frames 3
assert !ship.autopilot.active && ship.input_frames > 0
ship brake
wait until ship.speed == 0 && ship.input_frames == 0 timeout 480
ship autopilot on
wait until ship.nav.closing > 75 timeout 480
assert ship.autopilot.active && ship.autopilot.phase == "cruise"
assert ship.autopilot.altitude >= 1399 && ship.nav.turn > -1 && ship.nav.turn < 1
screenshot
wait until ship.autopilot.phase == "brake" timeout 1200
assert ship.speed > 20 && ship.nav.distance > 5
screenshot
wait until !ship.autopilot.active timeout 480
assert ship.nav.overhead && ship.nav.distance <= 5 && ship.speed == 0
assert ship.contacts == 0 && !camera.inside_solid
wait frames 10
assert ship.speed == 0 && ship.nav.overhead
screenshot
exit 0
