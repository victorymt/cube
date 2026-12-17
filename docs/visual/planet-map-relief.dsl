# Run at either 1280x720 or 640x480. All chart clicks use projected positions.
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
assert !world.map_relief && world.map_rasters == 0 && world.map_projections == 0
let origin = player.position
marker add ${origin.x + 840} ${origin.z + 500} amber East watch
marker target 1
map
map zoom 5
wait frames 6
let site0 = world.map_point
let regional = world.map_view
let rasters = world.map_rasters
let flat = world.map_target
assert !world.map_relief && world.map_projections == 0 && flat.z == 2
screenshot
# The named marker is 840 chart units east of center. Recover the actual
# width from its flat projection so this click scales with both windows.
let middle = world.map_focus
let half = (flat.x - middle.x) * regional.z / 1680
ui click ${middle.x + half - 98} ${middle.y - half + 25}
wait frames 6
assert world.map_relief && world.map_rasters == rasters && world.map_projections == 1
assert world.map_point == site0 && world.map_target != flat && world.map_target.z >= 1
assert world.map_tilt == 34 && world.map_azimuth == 32
let initial = world.map_target
screenshot
ui key e
wait frames 4
ui key up
wait frames 4
assert world.map_rasters == rasters && world.map_projections == 3
assert world.map_view == regional && world.map_target != initial
assert world.map_tilt == 42 && world.map_azimuth == 47
let moved = world.map_target
screenshot
ui click ${moved.x} ${moved.y}
wait frames 4
assert world.map_target == vec3(-1,-1,-1) && world.map_point == site0
ui click ${moved.x} ${moved.y}
wait frames 4
assert world.map_target == moved && world.map_projections == 3
ui key q
wait frames 4
ui key down
wait frames 4
assert world.map_target == initial && world.map_rasters == rasters
ui key right_bracket
wait frames 4
assert world.map_slice == "island" && world.map_span == vec3(2896,2896,3515)
assert world.map_point == site0 && world.map_rasters == rasters
screenshot
ui key g
wait frames 4
assert world.map_geology && world.map_sampled && world.map_sample_y == 3514
screenshot
ui key g
wait frames 4
ui key right_bracket
wait frames 4
assert world.map_slice == "upper" && world.map_point == site0 && !world.map_geology
screenshot
ui key right_bracket
wait frames 4
assert world.map_slice == "lower" && world.map_point == site0
screenshot
ui key right_bracket
wait frames 4
assert world.map_slice == "surface" && world.map_point == site0 && world.map_rasters == rasters
let center = world.map_focus
ui click ${center.x - 46} ${center.y + 21}
wait frames 5
assert world.map_point != site0 && world.map_focus.z >= 1
let pin = world.map_point
let pinned = world.map_focus
screenshot
ui key e
wait frames 4
assert world.map_point == pin && world.map_focus != pinned && world.map_rasters == rasters
screenshot
ui key c
wait frames 4
assert world.map_contours == 0 && world.map_rasters == rasters
screenshot
ui key j
wait frames 4
ui key e
wait frames 4
ui key escape
wait frames 4
assert world.map_azimuth == 47 && world.map_point == pin
ui key v
wait frames 4
assert !world.map_relief && world.map_point == pin && world.map_target == flat
screenshot
ui key v
wait frames 4
ui key page_up
wait frames 3
assert world.map_zooming && world.map_point == pin && world.map_rasters == rasters
wait until !world.map_zooming timeout 30
wait frames 3
assert world.map_view == vec3(regional.x,regional.y,2048) && world.map_point == pin
assert world.map_rasters == rasters + 1
# Repeated wheel input must leave the depth and terrain caches intact until
# the new chart settles. The world address of the pin is independent of it.
let zoom0 = world.map_focus
let builds = world.map_projections
ui wheel ${zoom0.x} ${zoom0.y} -1.5
wait frames 2
ui wheel ${zoom0.x} ${zoom0.y} -1.5
wait frames 2
assert world.map_zooming && world.map_point == pin && world.map_projections == builds
assert world.map_rasters == rasters + 1
wait until !world.map_zooming timeout 30
wait frames 3
assert world.map_view.z > 4095 && world.map_view.z < 4097 && world.map_point == pin
assert world.map_rasters == rasters + 2 && world.map_projections == builds + 1
map
wait frames 5
assert !world.map_relief && world.map_rasters == 0 && world.map_projections == 0
surface address 0 75292 130012 146 -1.749 0.17
wait frames 26
wait until stream.surface_ready && stream.cube.available timeout 7200
map
map zoom 5
wait frames 6
ui key v
wait frames 4
assert world.map_relief && world.map_point == world.cube_cell
screenshot
map
wait frames 4
exit 0
