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
# The observer and both aim points use the generated site's own frame.
surface monument ring 0 0 3600 -31500 0 0 0
wait frames 24
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
assert !scope.active && scope.hint && scope.pins == 0 && scope.target == 0
assert !camera.inside_solid && world.monument_kind == "ring"
assert render.coverage.monument_parts > 0
let normal = scope.fov
screenshot
ui key t
wait frames 6
assert scope.active && !scope.hint && scope.fov < normal / 2
assert scope.signal && scope.locked && scope.kind == "ring"
assert scope.key == world.monument_key && scope.range > 27000 && scope.range < 32000
let range = scope.range
screenshot
ui key h
wait frames 5
assert scope.target > 0 && scope.pins == 1
let pin = scope.target
ui key h
wait frames 5
assert scope.target == pin && scope.pins == 1
marker list
screenshot
surface monument ring 0 0 3600 -31500 12000 0 0
wait frames 6
assert scope.active && scope.signal && !scope.locked
ui key h
wait frames 4
assert scope.pins == 1 && scope.target == pin
screenshot
ui key t
wait frames 6
assert !scope.active && !scope.signal && !scope.locked && scope.fov > 65
ui key t
wait frames 5
assert scope.active
map
map zoom 10
wait frames 8
assert !scope.active && scope.pins == 1 && scope.target == pin
screenshot
map
wait frames 5
ship begin
wait frames 6
assert ship.nav.active && ship.nav.distance > range - 0.2 && ship.nav.distance < range + 0.2
assert !scope.active
screenshot
exit 0
