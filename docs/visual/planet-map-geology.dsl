# 1280 x 720. Read the generated core at a four-layer site, then a river bar.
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
assert !world.map_geology && !world.map_sampled
assert world.map_depth == -1 && world.map_sample == "none" && world.map_sample_y == 0
map
map zoom 5
wait frames 8
assert world.map_point == world.cube_cell && !world.map_geology
screenshot
ui key g
wait frames 4
assert world.map_geology && world.map_sampled && world.map_depth == 0
assert world.map_sample == site.ground && world.map_sample_y == site.ground_y
assert world.map_moisture == site.moisture
screenshot
# Click eight metres down, then step one cell in each direction.
ui click 749 330
wait frames 4
assert world.map_depth == 8 && world.map_sample == site.below
assert world.map_sample_y == site.ground_y - 8
ui key left
wait frames 4
assert world.map_depth == 7
ui key right
wait frames 4
assert world.map_depth == 8
screenshot
ui key right_bracket
wait frames 4
assert world.map_slice == "island" && world.map_sampled && world.map_depth == 8
assert world.map_sample_y == 3506 && world.map_sample == "Stone"
assert world.map_density == 2670 && world.map_hardness > 0.71 && world.map_hardness < 0.73
screenshot
ui key right_bracket
wait frames 4
ui click 680 330
wait frames 4
assert world.map_slice == "upper" && world.map_depth == 0 && world.map_sample_y == 153
screenshot
ui key right_bracket
wait frames 4
assert world.map_slice == "lower" && world.map_sample_y == -296
screenshot
ui click 98 570
wait frames 4
assert !world.map_present && world.map_geology && !world.map_sampled
assert world.map_density == -1 && world.map_hardness == -1 && world.map_moisture == -1
let pin = world.map_point
map zoom 6
wait frames 4
assert world.map_point == pin && !world.map_sampled
screenshot
ui key r
wait frames 4
assert world.map_point == world.cube_cell && world.map_sample_y == -296
ui click 565 655
wait frames 4
assert !world.map_geology && !world.map_sampled && world.map_slice == "lower"
map
wait frames 5
surface address 0 54256 234737 40 0 0
wait frames 26
wait until stream.surface_ready && stream.cube.available timeout 7200
map
wait frames 4
ui click 565 655
wait frames 4
assert world.map_geology && world.map_point == world.cube_cell
assert world.map_sample == "River Pebbles" && world.map_sample == site.ground
assert world.map_density == 1710 && world.map_moisture == site.moisture
screenshot
map
wait frames 4
assert !world.map_geology && !world.map_sampled
exit 0
