# The pilot chooses the landing spot on the floating island.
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
surface address 0 253291 224888 2580 1.48 0
wait frames 16
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
cell inspect address 0 253291 224888 3513
assert cell.known && cell.block == "Stone"
ship begin
view third
wait frames 12
assert ship.approach.pad == "ready" && ship.approach.clearance > 17
let startPoint = player.position
let startFuel = ship.fuel
screenshot
# Release and recapture the pointer. U never takes input away from the UI.
ui key tab
wait frames 2
ui key u
wait frames 2
assert !ship.land.active && ship.speed == 0
ui key tab
wait frames 2
ui key u
wait until ship.speed > 5 timeout 100
assert ship.land.active && ship.mode == "LANDING" && !ship.autopilot.active
assert ship.land.phase == "descend" && ship.approach.drift == 0
# Pausing freezes the trajectory. The map and the DSL pause use the same rule.
ui key escape
wait frames 2
assert game.paused && ship.land.active && player.velocity.y < -4
let pausedHeight = player.position.y
let pausedSpeed = player.velocity.y
wait frames 3
assert player.position.y == pausedHeight && player.velocity.y == pausedSpeed
ui key escape
wait frames 2
assert !game.paused && ship.land.active && player.velocity.y < -4
map
wait frames 2
let chartHeight = player.position.y
let chartSpeed = player.velocity.y
wait frames 3
assert chartSpeed < -4 && player.position.y == chartHeight && player.velocity.y == chartSpeed
map
pause on
wait frames 2
assert game.paused && ship.land.active && player.velocity.y < -4
pause off
wait frames 2
assert !game.paused && ship.land.active && player.velocity.y < -4
ui key u
wait until !ship.land.active && ship.speed == 0 timeout 150
assert ship.contacts == 0 && ship.approach.clearance > 10
ui key u
wait until ship.speed > 4 timeout 100
ui key x
wait until !ship.land.active && ship.speed == 0 timeout 150
assert ship.mode == "MANEUVER" && ship.contacts == 0
ship land on
wait until ship.speed > 4 timeout 100
ship land off
wait until !ship.land.active && ship.speed == 0 timeout 150
assert ship.contacts == 0 && ship.approach.pad == "ready"
ship land on
wait until ship.land.phase == "flare" timeout 360
assert ship.approach.clearance <= 2 && ship.approach.descent < 3.2
assert ship.driving && !ship.docked && ship.contacts == 0
screenshot
wait until ship.land.active && ship.approach.clearance < 0.18 timeout 240
assert ship.speed > 0 && ship.speed < 0.32 && ship.contacts == 0
ship exit
assert ship.driving && !ship.docked
wait until !ship.land.active timeout 240
assert ship.contact && ship.contacts == 1 && ship.waits == 0 && ship.speed == 0
assert ship.approach.landing == "ready" && ship.fuel < startFuel
assert player.position.y > 3513.99 && player.position.y < 3514.02
assert player.position.x == startPoint.x && player.position.z == startPoint.z
assert ship.travelled > 17.98 && ship.travelled < 18.01 && !camera.inside_solid
wait frames 6
screenshot
ui key tab
wait frames 2
ui key e
wait frames 2
assert ship.driving && !ship.docked
ui key tab
wait frames 2
ui key e
wait frames 8
assert !ship.driving && ship.docked && !ship.land.active
exit 0
