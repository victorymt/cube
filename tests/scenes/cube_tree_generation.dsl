# A generated Scots pine. The trunk is solid, the crown is a flora mesh.
# Use natural ground for all three radial addresses, including the shoreline.
assert game.screen == "start"
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
weather force clear 0 36000
world time 0.4
wait until world.surface_topology == "cube-grid" timeout 1800
wait until stream.cube.active timeout 1800
wait until stream.surface_ready timeout 1800
fly on
surface address 0 156930 147781 24 0 -0.25
wait until stream.surface_ready timeout 1800
let root = world.cube_cell
assert site.available && site.ground == "Grass"
let base = site.ground_y + 1
cell inspect address ${root.x} ${root.y} ${root.z} ${base}
wait until cell.known timeout 1800
assert cell.block == "Scots Pine Log" && cell.water_volume == 0
flora near 64
assert flora.near_active && flora.near_count > 0
assert flora.near_nearest_kind == "home_tree"
assert flora.near_nearest_taxon == "Scots Pine"
let tree = flora.near_nearest_root
assert tree.y == base - 1 && flora.near_nearest_bounds_max.y > base + 8
# Drop onto dry ground outside the trunk before picking the actual wood.
teleport ${tree.x} ${base + 3} ${tree.z - 4} 0 0
fly off
wait until player.velocity.y == 0 && player.position.y < base + 0.1 timeout 600
assert !water.feet_submerged && !camera.inside_solid
render pick 640 360
assert render.pick.hit && render.pick.block == "Scots Pine Log"
assert render.pick.flora && render.pick.flora_taxon == "Scots Pine"
assert render.pick.flora_root == vec3(root.y, tree.y, root.z)
# Frame the crown and trunk of the same tree for the mesh submission check.
fly on
teleport ${tree.x} ${base + 4} ${tree.z - 11} 0 0
look at ${tree.x} ${base + 7} ${tree.z}
wait frames 5
wait until stream.surface_ready && render.coverage.live_pending == 0 timeout 1800
screenshot
# Waterlogged moss and dry leaf litter use the same sites as TestGeneratedHomeCover.
surface address 0 117781 82488 3 0 -1.2
let shore = world.cube_cell
cell inspect address ${shore.x} ${shore.y} ${shore.z} ${site.ground_y + 1}
wait until cell.known timeout 1800
assert cell.block == "Moss Carpet" && cell.water_volume == 255
surface address 0 156992 147719 3 0 -1.2
let forest = world.cube_cell
cell inspect address ${forest.x} ${forest.y} ${forest.z} ${site.ground_y + 1}
wait until cell.known timeout 1800
assert cell.block == "Leaf Litter" && cell.water_volume == 0
exit 0
