# Exercise mode transitions at 640x480 as well as the default size.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.46
fly on
surface monument ring 0 0 3600 -31500 0 0 0
wait frames 24
wait until stream.surface_ready && !ecology.catchup_pending && render.coverage.far_pending == 0 timeout 7200
let normal = camera.fov
ui key t
wait frames 4
assert scope.active && scope.locked && scope.kind == "ring"
let lens = camera.fov
ui key h
wait frames 4
assert scope.target > 0 && scope.pins == 1
let pin = scope.target
screenshot
# Enter photography at the present framing, then leave with the unaided view.
ui key f2
wait frames 4
assert camera.photo && !scope.active && camera.fov == lens
photo fov 47
ui key t
ui key h
ui key g
ui key c
wait frames 4
assert camera.photo && camera.fov == 47 && !scope.active && scope.pins == 1
screenshot
ui key f2
wait frames 4
wait until !camera.returning && stream.surface_ready timeout 7200
assert !camera.photo && !scope.active && camera.fov == normal
marker add 100 100 amber North-western-landing-shelf-over-the-central-valley-营地
map
map zoom 10
wait frames 4
ui key f2
ui key t
ui key h
ui key g
wait frames 4
assert !camera.photo && !scope.active && scope.pins == 2 && scope.target == pin
assert world.map_view.z == 131072 && world.map_contours > 0
screenshot
ui key c
wait frames 4
assert world.map_contours == 0
ui key c
wait frames 4
assert world.map_contours > 0
ui key j
wait frames 4
ui wheel 320 240 -1
ui wheel 320 240 1
ui key c
wait frames 4
assert !world.map_zooming && world.map_view.z == 131072 && world.map_contours > 0
screenshot
ui key e
wait frames 4
screenshot
ui key backspace
wait frames 3
ui key enter
wait frames 4
marker list
ui key j
wait frames 4
ui key n
wait frames 4
assert scope.pins == 3 && scope.target == pin
screenshot
ui key escape
wait frames 4
ui key left_bracket
wait frames 4
assert world.map_slice == "lower"
screenshot
map
wait frames 5
ship begin
wait frames 5
ship cruise 150
wait until ship.speed > 5 timeout 300
ui key t
ui key h
wait frames 4
assert !scope.active && scope.target == pin && ship.nav.active && ship.target_speed == 150
assert ship.approach.active && ship.nav.distance > 27000
screenshot
ui key f2
wait frames 4
let speed = ship.speed
ui key g
ui key c
wait frames 6
assert camera.photo && ship.speed == speed && ship.nav.active && ship.target_speed == 150
ui key escape
wait frames 4
wait until !camera.returning && ship.speed > speed timeout 7200
assert !camera.photo && !scope.active && ship.nav.active && ship.target_speed == 150
ship brake
wait until ship.speed == 0 timeout 1200
exit 0
