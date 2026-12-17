terrain flat
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 3
weather damage off
weather force clear 0 36000
world time 0.40
fly on
teleport 4.17 130 -1.8 0 0
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 7200
wait frames 12
assert !target.hit

# Stone
block set 4 131 2 3
wait frames 12
assert target.hit && target.block == "Stone" && !target.subvoxel
let before3 = inventory.count.3
screenshot
mouse left
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.3 == before3 + 1
screenshot
undo
wait frames 8
cell inspect 4 131 2
assert cell.known && cell.block == "Stone" && inventory.count.3 == before3
redo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.3 == before3 + 1
undo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Stone" && inventory.count.3 == before3
undo
wait frames 42
assert !target.hit

# Glass
block set 4 131 2 20
wait frames 12
assert target.hit && target.block == "Glass" && !target.subvoxel
let before20 = inventory.count.20
screenshot
mouse left
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.20 == before20 + 1
screenshot
undo
wait frames 8
cell inspect 4 131 2
assert cell.known && cell.block == "Glass" && inventory.count.20 == before20
redo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.20 == before20 + 1
undo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Glass" && inventory.count.20 == before20
undo
wait frames 42
assert !target.hit

# Iron Ore
block set 4 131 2 27
wait frames 12
assert target.hit && target.block == "Iron Ore" && !target.subvoxel
let before27 = inventory.count.27
screenshot
mouse left
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.27 == before27 + 1
screenshot
undo
wait frames 8
cell inspect 4 131 2
assert cell.known && cell.block == "Iron Ore" && inventory.count.27 == before27
redo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Air" && inventory.count.27 == before27 + 1
undo
wait frames 5
cell inspect 4 131 2
assert cell.known && cell.block == "Iron Ore" && inventory.count.27 == before27
undo
wait frames 42
assert !target.hit
exit 0
