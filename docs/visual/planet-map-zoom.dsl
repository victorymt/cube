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
assert world.map_view == vec3(0,0,0) && !world.map_zooming
map
map zoom 5
wait frames 8
assert world.map_view.z == 4096 && world.map_interval > 0 && world.map_contours > 0
let initial = world.map_view
let lines = world.map_contours
ui click 189 531
wait frames 3
let pin = world.map_point
assert pin != world.cube_cell
screenshot
ui key c
wait frames 3
assert world.map_contours == 0 && world.map_point == pin
screenshot
ui key c
wait frames 3
assert world.map_contours == lines
ui wheel 189 531 1.5
wait frames 2
assert world.map_zooming && world.map_view.z < 4096 && world.map_view.z > 2896
assert world.map_point == pin
screenshot
wait until !world.map_zooming timeout 30
assert world.map_view.z > 2896 && world.map_view.z < 2897
assert world.map_view.x < initial.x - 299 && world.map_view.x > initial.x - 301
assert world.map_view.y < initial.y - 299 && world.map_view.y > initial.y - 301
screenshot
ui key right_bracket
wait frames 3
assert world.map_point == pin && world.map_slice == "island"
screenshot
ui key right_bracket
wait frames 3
assert world.map_point == pin && world.map_slice == "upper"
screenshot
ui key right_bracket
wait frames 3
assert world.map_point == pin && world.map_slice == "lower"
let original_bed = world.map_span
screenshot
ui wheel 189 531 -1.5
wait frames 3
assert world.map_zooming && world.map_point == pin
screenshot
wait until !world.map_zooming timeout 30
assert world.map_view.z > 4095 && world.map_view.z < 4097
assert world.map_span == original_bed && world.map_point == pin
screenshot
ui key page_down
wait frames 3
assert world.map_zooming && world.map_view.z > 4096
wait until !world.map_zooming timeout 30
assert world.map_view.z > 8191 && world.map_view.z < 8193
assert world.map_point == pin && world.map_span == original_bed
ui click 98 110
wait frames 16
assert world.map_view.z > 4095 && world.map_view.z < 4097
assert world.map_point == pin
ui key r
wait frames 3
assert world.map_point == world.cube_cell
map
wait frames 4
assert !world.map_zooming && world.map_contours == 0
exit 0
