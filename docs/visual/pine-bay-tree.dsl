# Pine Bay natural wood, fine selection, harvest, history, flight and persistence.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
hud debug off
view distance 5
weather damage off
weather force clear 0 36000
world time 0.4
fly on
surface address 0 156930 147781 24 0 0
wait until stream.cube.local_terrain_ready timeout 2400
let root = world.cube_cell
assert site.available && site.ground == "Grass"
let base = site.ground_y + 1
cell inspect address ${root.x} ${root.y} ${root.z} ${base}
wait until cell.known timeout 1800
assert cell.block == "Scots Pine Log" && cell.water_volume == 0
flora near 64
assert flora.near_count > 0 && flora.near_nearest_taxon == "Scots Pine"
let tree = flora.near_nearest_root
assert tree.y == base - 1
teleport ${tree.x} ${base + 0.2} ${tree.z - 4} 0 0
wait frames 55
assert target.subvoxel && target.block == "Scots Pine Log"
assert target.address.face == root.x && target.address.u == root.y && target.address.v == root.z
assert target.address.radial == base + 1
let pine = target.owner
let stock = inventory.count.145
let distance = target.distance
render pick 640 360
screenshot
# The ray clears bark inside the former full-sized log.
teleport ${tree.x + 0.52} ${base + 0.2} ${tree.z - 4} 0 0
wait frames 4
assert !target.subvoxel || target.owner != pine
# Clear the flared roots and move past the narrow trunk before cutting it.
teleport ${tree.x + 0.8} ${base + 1.15} ${tree.z - 4} 0 0
wait frames 4
input 1 0 0 0 60
wait frames 65
assert player.position.z > tree.z + 0.5
teleport ${tree.x} ${base + 0.2} ${tree.z - 4} 0 0
wait frames 4
mouse left
wait frames 20
assert inventory.count.145 == stock + 1 && !target.subvoxel
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 3}
assert cell.known && cell.block == "Air"
render pick 640 360
screenshot
undo
wait frames 16
assert inventory.count.145 == stock && target.subvoxel && target.owner == pine
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 3}
assert cell.known && cell.block == "Scots Pine Log"
assert target.distance > distance - 0.01 && target.distance < distance + 0.01
redo
wait frames 16
assert inventory.count.145 == stock + 1 && !target.subvoxel
# The stump still blocks forward motion.
input 1 0 0 0 60
wait frames 65
assert player.position.z < tree.z - 0.5 && player.position.z > tree.z - 1.7
teleport ${tree.x} ${base + 0.2} ${tree.z - 4} 0 0
wait frames 6
save
teleport ${tree.x - 13} ${base + 85} ${tree.z - 45} 0.09 -0.45
wait until stream.cube.local_terrain_ready timeout 2400
wait frames 65
screenshot
input 1 0 -1 1 100
wait until player.input_frames == 0 timeout 300
screenshot
input -1 0 1 1 100
wait until player.input_frames == 0 timeout 300
screenshot
teleport ${tree.x} ${base + 115} ${tree.z - 310} 0 -0.35
wait until stream.cube.local_terrain_ready timeout 2400
wait frames 80
assert render.coverage.far_missing == 0 && render.coverage.far_edited > 0
screenshot
teleport ${tree.x} ${base + 0.2} ${tree.z - 4} 0 0
wait until stream.cube.local_terrain_ready timeout 2400
wait frames 35
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 3}
assert cell.known && cell.block == "Air"
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 1}
assert cell.known && cell.block == "Air" && !target.subvoxel
screenshot
load
wait until stream.cube.local_terrain_ready timeout 2400
wait frames 35
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 3}
assert cell.known && cell.block == "Air"
cell inspect address ${root.x} ${root.y} ${root.z} ${base + 1}
assert cell.known && cell.block == "Air" && !target.subvoxel
assert inventory.count.145 == stock + 1
screenshot
exit 0
