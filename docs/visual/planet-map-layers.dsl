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
surface address 0 253265 224861 40 0 0
wait frames 26
wait until stream.surface_ready && stream.cube.available timeout 7200
assert world.map_slice == "closed" && !world.map_present
assert world.cube_cell == vec3(0,253265,224861)
map
wait frames 12
assert world.map_slice == "surface" && world.map_present
assert world.map_point == world.cube_cell
map zoom 5
wait frames 8
screenshot
ui key right_bracket
wait frames 6
assert world.map_slice == "island" && world.map_present
assert world.map_point == world.cube_cell
assert world.map_span == vec3(2896,2896,3515)
screenshot
ui key right_bracket
wait frames 6
assert world.map_slice == "upper" && world.map_present && !world.map_shaft
assert world.map_span == vec3(154,154,257)
screenshot
ui key right_bracket
wait frames 6
assert world.map_slice == "lower" && world.map_present && !world.map_shaft
assert world.map_span == vec3(-295,-197,116)
screenshot
ui click 98 570
wait frames 8
assert !world.map_present && world.map_point != world.cube_cell
let pin = world.map_point
assert world.map_span == vec3(0,0,0)
map zoom 6
wait frames 8
assert !world.map_present && world.map_point == pin
screenshot
ui click 1036 48
wait frames 8
assert world.map_slice == "upper" && world.map_point == pin
ui click 610 104
wait frames 8
assert world.map_point == world.cube_cell && world.map_present
map
wait frames 5
assert world.map_slice == "closed" && !world.map_present
surface address 0 253521 224509 40 0 0
wait frames 26
wait until stream.surface_ready && stream.cube.available timeout 7200
map
map zoom 4
ui key left_bracket
wait frames 8
assert world.map_slice == "lower" && world.map_present && world.map_shaft
assert world.map_point == world.cube_cell
let shaft = world.map_span
assert shaft.x < shaft.y && shaft.z > shaft.y + 350
screenshot
ui key left_bracket
wait frames 8
assert world.map_slice == "upper" && world.map_shaft && world.map_span == shaft
screenshot
map
wait frames 6
exit 0
