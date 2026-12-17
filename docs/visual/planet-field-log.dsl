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
let first = world.cube_cell
map
wait frames 5
map zoom 5
wait frames 5
ui click 144 111
wait frames 4
screenshot
ui key n
wait frames 4
ui key n
wait frames 4
marker list
ui key j
wait frames 4
ui key left_bracket
wait frames 6
assert world.map_slice == "lower" && world.map_span == vec3(-295,-197,116)
ui key j
wait frames 4
ui click 820 196
wait frames 4
marker list
screenshot
ui key escape
wait frames 4
ui click 98 570
wait frames 5
assert !world.map_present && world.map_point != first
ui key j
wait frames 4
ui key n
wait frames 5
marker list
screenshot
ui key j
wait frames 4
map
wait frames 5
surface address 0 253521 224509 40 0 0
wait frames 26
wait until stream.surface_ready && stream.cube.available timeout 7200
map
wait frames 5
ui key left_bracket
wait frames 4
assert world.map_slice == "lower" && world.map_shaft
ui key j
wait frames 4
ui key n
wait frames 4
ui key j
wait frames 4
ui key left_bracket
wait frames 4
assert world.map_slice == "upper" && world.map_shaft
ui key j
wait frames 4
ui key n
wait frames 4
marker list
ui key down
wait frames 4
screenshot
ui key enter
wait frames 8
assert world.map_point == first
marker list
map
wait frames 6
save
wait frames 10
marker remove 2
marker list
load
wait frames 32
wait until game.screen == "playing" && stream.surface_ready timeout 7200
marker list
map
wait frames 6
ui key j
wait frames 4
screenshot
ui key e
wait frames 4
screenshot
# Remove the suffix " / lake" and save the edited shaft name.
repeat 7 {
    ui key backspace
    wait frames 2
}
ui key enter
wait frames 4
marker list
map
wait frames 4
exit 0
