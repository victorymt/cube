# Synthetic bridge and stone piers over Pine Bay. Compare the opening and water.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
weather damage off
weather force clear 0 36000
world time 0.5
fly on
view distance 12
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport 91 94 360 0 -0.24
wait until stream.surface_ready && stream.cube.available timeout 1800
wait frames 140
block set 78 97 389 Red
block set 79 97 389 Red
block set 80 97 389 Red
block set 81 97 389 Red
block set 82 97 389 Red
block set 83 97 389 Red
block set 84 97 389 Red
block set 85 97 389 Red
block set 86 97 389 Red
block set 87 97 389 Red
block set 88 97 389 Red
block set 89 97 389 Red
block set 90 97 389 Red
block set 91 97 389 Red
block set 92 97 389 Red
block set 93 97 389 Red
block set 94 97 389 Red
block set 95 97 389 Red
block set 96 97 389 Red
block set 97 97 389 Red
block set 98 97 389 Red
block set 99 97 389 Red
block set 100 97 389 Red
block set 101 97 389 Red
block set 102 97 389 Red
block set 103 97 389 Red
block set 104 97 389 Red
block set 78 86 389 Stone
block set 104 86 389 Stone
block set 78 87 389 Stone
block set 104 87 389 Stone
block set 78 88 389 Stone
block set 104 88 389 Stone
block set 78 89 389 Stone
block set 104 89 389 Stone
block set 78 90 389 Stone
block set 104 90 389 Stone
block set 78 91 389 Stone
block set 104 91 389 Stone
block set 78 92 389 Stone
block set 104 92 389 Stone
block set 78 93 389 Stone
block set 104 93 389 Stone
block set 78 94 389 Stone
block set 104 94 389 Stone
block set 78 95 389 Stone
block set 104 95 389 Stone
block set 78 96 389 Stone
block set 104 96 389 Stone
render debug lod-reference
wait frames 3
screenshot
render debug lod-material
wait frames 3
screenshot
render debug lod-adaptive
wait frames 3
screenshot
render debug lod-adaptive-material
wait frames 3
screenshot
exit 0
