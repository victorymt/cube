# Same hull, air, start point and controls. Compare the velocity vector
# during a 90 degree turn, then approach a pin at the same airspeed.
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
ship begin
look 0 0
assert ship.loadout == "explorer" && ship.mass_kg == 12000
save
# Settle terrain at both stationary starting points before measuring the first second.
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.far_tickets == 0 timeout 10500
ship input 1 0 0 60
wait until ship.input_frames == 0 timeout 180
assert ship.speed > 26 && ship.speed < 31
screenshot
ship cruise 60
wait until ship.speed > 59.99 timeout 360
look 1.570796 0
wait frames 60
assert player.velocity.x > 28 && player.velocity.z < 33
screenshot
ship brake
wait until !ship.braking && ship.speed == 0 timeout 540
look 0 0
ship cruise 60
wait until ship.speed > 59.99 timeout 540
let light = player.position
marker add ${light.x} ${light.z + 125} amber Brake check
marker target 1
wait frames 2
assert !ship.nav.brake && ship.braking_distance > 37 && ship.braking_distance < 38
screenshot
let lightTrip = ship.travelled
ship brake
wait until !ship.braking && ship.speed == 0 timeout 540
assert ship.travelled - lightTrip > 35 && ship.travelled - lightTrip < 41
assert ship.nav.distance > 65 && ship.contacts == 0 && ship.waits == 0
screenshot

load
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
assert ship.driving && ship.speed == 0 && !ship.nav.active
ship loadout laden
assert ship.loadout == "laden" && ship.mass_kg == 48000
# Settle terrain at both stationary starting points before measuring the first second.
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.far_tickets == 0 timeout 10500
ship input 1 0 0 60
wait until ship.input_frames == 0 timeout 180
assert ship.speed > 6 && ship.speed < 8
screenshot
ship cruise 60
wait until ship.speed > 59.99 timeout 540
look 1.570796 0
wait frames 60
assert player.velocity.x > 3 && player.velocity.x < 8 && player.velocity.z > 49
screenshot
ship brake
wait until !ship.braking && ship.speed == 0 timeout 540
look 0 0
ship cruise 60
wait until ship.speed > 59.99 timeout 540
let heavy = player.position
marker add ${heavy.x} ${heavy.z + 125} amber Brake check
marker target 1
wait frames 2
assert ship.nav.brake && ship.braking_distance > 149 && ship.braking_distance < 151
screenshot
let heavyTrip = ship.travelled
ship brake
wait until !ship.braking && ship.speed == 0 timeout 540
assert ship.travelled - heavyTrip > 147 && ship.travelled - heavyTrip < 154
assert ship.nav.distance > 15 && ship.nav.distance < 40 && !ship.nav.brake
screenshot

# The pilot waited too long to stop over the pin. Let the same laden drive
# turn around and make a controlled return without changing its payload.
ship autopilot on
wait until ship.autopilot.phase == "brake" timeout 720
assert ship.loadout == "laden" && ship.speed > 5
wait until !ship.autopilot.active timeout 480
assert ship.speed == 0 && ship.nav.overhead && ship.nav.distance <= 5
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
ship loadout explorer
assert ship.mass_kg == 12000
exit 0
