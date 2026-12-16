# Four ground materials and sixteen decorations.
terrain flat
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 6
weather damage off
weather force clear 0 36000
world time 0.45
fly on
teleport 0.5 9 0 0 -0.22
wait until stream.surface_ready timeout 1800
assert block.catalog_count == 438 && block.natural_count == 112
block set -3 9 5 Wet Sand
block set -1 9 5 River Pebbles
block set 1 9 5 Cracked Mud
block set 3 9 5 Rooted Dirt
block set -3 9 15 Daisy
block set -1 9 15 Buttercup
block set 1 9 15 Cornflower
block set 3 9 15 Poppy
block set -3 9 25 Lupine
block set -1 9 25 Wild Strawberry
block set 1 9 25 Berry Bush
block set 3 9 25 Wood Sorrel
block set -3 9 35 Chanterelle
block set -1 9 35 Dry Grass
block set 1 9 35 Desert Scrub
block set 3 9 35 Cattail
block set -3 9 45 Marsh Iris
block set -1 9 45 Eelgrass
block set 1 9 45 Pine Litter
block set 3 9 45 Clover
teleport 0.5 10 1 0 -0.35
wait until stream.surface_ready timeout 1800
wait frames 80
screenshot
teleport 0.5 9 11 0 -0.18
wait until stream.surface_ready timeout 1800
wait frames 80
screenshot
teleport 0.5 9 21 0 -0.18
wait until stream.surface_ready timeout 1800
wait frames 80
screenshot
teleport 0.5 9 31 0 -0.18
wait until stream.surface_ready timeout 1800
wait frames 80
screenshot
teleport 0.5 10 41 0 -0.35
wait until stream.surface_ready timeout 1800
wait frames 80
screenshot
teleport -3 9 12 0 -0.31
wait until stream.surface_ready timeout 1800
wait frames 35
cell inspect -3 9 15
assert cell.known && cell.block == "Daisy"
assert target.block == "Daisy"
let stock = inventory.count.166
let face = target.address.face
let u = target.address.u
let v = target.address.v
let radius = target.address.radial
mouse left
wait frames 5
cell inspect address ${face} ${u} ${v} ${radius}
assert cell.known && cell.block == "Air" && inventory.count.166 == stock + 1
undo
wait frames 2
cell inspect address ${face} ${u} ${v} ${radius}
assert cell.known && cell.block == "Daisy" && inventory.count.166 == stock
save
wait frames 20
load
wait until stream.surface_ready timeout 1800
wait frames 50
cell inspect -3 9 15
assert cell.known && cell.block == "Daisy"
# Contain a full water cell and harvest the plant without draining it.
teleport -3 9 12 0 -0.31
wait until stream.surface_ready timeout 1800
block set -3 8 15 Stone
block set -4 9 15 Stone
block set -2 9 15 Stone
block set -3 9 16 Stone
block set -3 9 14 Stone
block set -3 9 15 Water
block set -3 9 15 Eelgrass
teleport -3 11 14 0 -1.24
wait frames 15
cell inspect -3 9 15
assert cell.known && cell.block == "Eelgrass" && cell.water_volume == 255
let grass = inventory.count.179
mouse left
wait frames 15
cell inspect -3 9 15
assert cell.block == "Air" && cell.water_volume == 255 && inventory.count.179 == grass + 1
undo
wait frames 10
cell inspect -3 9 15
assert cell.block == "Eelgrass" && cell.water_volume == 255 && inventory.count.179 == grass
exit 0
