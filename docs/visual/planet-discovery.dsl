# A traveller records the clearing, identifies a radio signal and takes off.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
world time 0.40
wait frames 30
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 60
assert !camera.inside_solid && player.velocity.y == 0 && !water.feet_submerged
assert !ship.driving && !ship.docked && !scope.active && scope.pins == 0
let home = player.position
let startPoint = world.monument_local
screenshot
map
wait frames 5
assert world.map_slice == "surface" && world.map_present
let clearing = world.map_point
ui key j
wait frames 4
ui key n
wait frames 5
assert scope.pins == 1 && scope.target == 0
screenshot
ui key enter
wait frames 6
assert scope.target > 0 && world.map_point == clearing
let originPin = scope.target
map
wait frames 6
input 1 0 0 0 120
wait until player.input_frames == 0 || camera.inside_solid timeout 320
wait frames 6
assert !camera.inside_solid && world.monument_local.z > startPoint.z + 7
screenshot
ui key t
wait frames 6
screenshot
assert scope.active && scope.signal && !scope.locked
ui key h
wait frames 4
assert scope.target == originPin && scope.pins == 1
# Follow the amber diamond upward to the aperture.
look delta 0 0.086
wait frames 6
screenshot
assert scope.active && scope.signal && scope.locked && scope.kind == "ring"
assert scope.key == world.monument_key && scope.range > 17000
let range = scope.range
let beacon = scope.key
ui key h
wait frames 6
assert scope.pins == 2 && scope.target > 0 && scope.target != originPin
let signalPin = scope.target
map
wait frames 6
assert !scope.active && scope.target == signalPin
ui key j
wait frames 4
ui key down
wait frames 4
ui key enter
wait frames 6
assert scope.target == originPin && world.map_point == clearing
ui key j
wait frames 4
ui key up
wait frames 5
screenshot
ui key enter
wait frames 6
assert scope.target == signalPin && world.map_point != clearing
let site = world.map_point
marker list
map
wait frames 6
ui key 0
look -2.93996 -0.34
wait frames 12
mouse right
wait frames 15
screenshot
assert ship.docked && target.block == "Spaceship"
mouse right
wait frames 12
assert ship.driving && !ship.docked && ship.nav.active && ship.speed == 0
assert ship.nav.distance > range - 6 && ship.nav.distance < range + 6
let pad = player.position
let fuel = ship.fuel
view third
ui key g
wait frames 8
screenshot
assert ship.autopilot.active && ship.mode == "WAYPOINT"
wait until ship.nav.closing > 35 || !ship.autopilot.active timeout 3200
screenshot
assert ship.autopilot.active && ship.nav.closing > 35 && ship.fuel < fuel
assert ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid

# G follows the selected radio pin. Neither the bearing nor the terrain
# clearance is scripted. Wait for actual distance, allowing time to climb.
wait until ship.nav.distance < range * 0.65 || !ship.autopilot.active timeout 7200
assert ship.autopilot.active && ship.nav.active && scope.target == signalPin
assert ship.nav.closing > 100 && ship.nav.eta > 0 && ship.autopilot.altitude >= 2400
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until ship.nav.distance < range * 0.25 || !ship.autopilot.active timeout 16000
screenshot
assert ship.autopilot.active && scope.target == signalPin
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
wait until !ship.autopilot.active timeout 16000
wait frames 10
screenshot
assert ship.nav.overhead && ship.nav.distance <= 5 && ship.speed == 0
assert ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid
assert world.monument_kind == "ring" && world.monument_key == beacon
assert world.monument_local.x > -6 && world.monument_local.x < 6
assert world.monument_local.z > -6 && world.monument_local.z < 6
let outbound = ship.travelled
let turnFuel = ship.fuel
assert outbound > range && turnFuel < fuel
# At the ring, reselect the departure in the log. No synthetic waypoint.
map
wait frames 6
assert world.map_point != clearing && scope.target == signalPin
ui key j
wait frames 4
ui key down
wait frames 4
screenshot
ui key enter
wait frames 6
assert scope.target == originPin && world.map_point == clearing
assert scope.pins == 2 && world.map_point != site
marker list
map
wait frames 6
assert ship.nav.active && !ship.nav.overhead && ship.speed == 0
assert ship.nav.distance > range && ship.nav.distance < range + 18
ui key g
wait frames 8
assert ship.autopilot.active && !ship.land.active && scope.target == originPin
wait until ship.nav.distance < range * 0.90 || !ship.autopilot.active timeout 4800
screenshot
assert ship.autopilot.active && ship.nav.closing > 100 && ship.nav.eta > 0
wait until ship.nav.distance < 400 || !ship.autopilot.active timeout 16000
screenshot
assert ship.autopilot.phase == "brake" && ship.nav.brake && ship.speed > 0
wait until !ship.autopilot.active timeout 720
assert ship.speed == 0 && ship.nav.overhead && ship.nav.distance <= 5
assert ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid
assert ship.travelled > outbound + range && ship.fuel < turnFuel
look 0.725232 -1.4
wait frames 10
screenshot

# The log marks the start of the walk. Move the last few metres sideways
# to the take-off point before descending. Longitude scale here is 0.543.
look at ${player.position.x + (pad.x - player.position.x) * 0.543} ${player.position.y + 1.62} ${pad.z}
ship cruise 4
wait until (player.position.x - pad.x)*(player.position.x - pad.x)*0.295 + (player.position.z - pad.z)*(player.position.z - pad.z) < (ship.braking_distance + 0.06)*(ship.braking_distance + 0.06) || ship.contact timeout 480
ship brake
wait until !ship.braking && ship.speed == 0 timeout 120
assert player.position.x > pad.x - 0.25 && player.position.x < pad.x + 0.25
assert player.position.z > pad.z - 0.25 && player.position.z < pad.z + 0.25
look 0.725232 -1.4
ship cruise 0
# Each vertical input window lasts at most ten seconds. Refresh it only
# while the descent needs thrust, leaving room to brake before the treetops.
repeat 4 {
    ship input 0 0 -1 600
    wait until player.position.y < pad.y + 140 + ship.braking_distance || ship.input_frames < 10 || ship.contact timeout 1200
}
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1440
assert ship.contacts == 0 && player.position.y > pad.y + 65 && player.position.y < pad.y + 165
ship cruise 0
ship input 0 0 -0.15 400
wait until player.position.y < pad.y + 32 + ship.braking_distance || ship.contact timeout 680
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1440
wait until stream.surface_ready && stream.cube.ready > 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
look -2.93996 -0.34
wait frames 12
screenshot
assert ship.approach.pad == "ready" && ship.approach.clearance > 10
let approach = player.position
ui key u
wait frames 8
assert ship.land.active && !ship.autopilot.active && ship.approach.drift == 0
wait until ship.land.phase == "flare" || !ship.land.active timeout 820
assert ship.land.active && ship.contacts == 0 && ship.approach.clearance <= 2
screenshot
wait until !ship.land.active timeout 380
assert ship.contact && ship.contacts == 1 && ship.speed == 0 && ship.waits == 0
assert player.position.x == approach.x && player.position.z == approach.z
assert ship.approach.landing == "ready" && !camera.inside_solid
screenshot
ui key e
wait frames 24
assert !ship.driving && ship.docked && !ship.nav.active && !ship.autopilot.active
assert ship.contacts == 1 && ship.waits == 0 && ship.fuel > 0
screenshot
view first
look at ${player.position.x + (home.x - player.position.x) * 0.543} ${home.y + 1.62} ${home.z}
input 1 0 0 0 120
wait until (player.position.x - home.x)*(player.position.x - home.x) + (player.position.z - home.z)*(player.position.z - home.z) < 0.50 || player.input_frames == 0 timeout 220
input scripted
look 0.725232 0.106848
wait frames 90
assert ship.docked && !ship.driving && !camera.inside_solid && player.velocity.y == 0
assert player.position.x > home.x - 1 && player.position.x < home.x + 1
assert player.position.z > home.z - 1 && player.position.z < home.z + 1
assert player.position.y > home.y - 0.1 && player.position.y < home.y + 0.1
assert scope.pins == 2 && scope.target == originPin
screenshot
exit 0
