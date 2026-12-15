# The equator and prime meridian are both cube chunk boundaries.
terrain flat
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 6
weather damage off
weather force clear 0 36000
world time 0.40
fly on
teleport 0 130 0 0 0
wait until stream.cube.local_terrain_ready timeout 1800
render subvoxel on
# No teleport required to escape the rock after spawning the sample.
assert player.position.z < -1.65 && player.position.z > -1.85
input -1 0 0 0 10
wait frames 12
assert player.position.z < -2.1
# Ray through the window, across z=0, to a real terrain edit.
teleport 4.17 130 -1.8 0 0
wait frames 5
assert !target.hit
block set 4 131 2 Glass
wait frames 4
assert target.block == "Glass" && !target.subvoxel
assert target.address.radial == 131
render pick 640 360
screenshot
input 1 0 0 0 60
wait frames 65
assert player.position.z > -0.6 && player.position.z < -0.45
# Remove the sill as one edit, interleaved with ordinary cube undo.
render subvoxel carve 27 0 -2 43 8 2
undo
undo
assert !target.hit
redo
assert target.block == "Glass"
input 1 0 0 0 15
wait frames 18
assert player.position.z < -0.45
redo
input 1 0 0 0 40
wait frames 45
assert player.position.z > 0.6
teleport 4.17 130 -3 0 0
wait frames 4
screenshot
# A click on the jamb carves only the outer layer.
teleport 2.84 130 -2 0 0
wait frames 4
assert target.subvoxel && target.owner == 4 && target.fine.z == -2
let front = target.distance
mouse right
wait frames 4
assert target.fine.z == -1 && target.distance > front + 0.12 && target.distance < front + 0.13
undo
assert target.fine.z == -2
redo
assert target.fine.z == -1
# The rock admits the ray but not a player.
teleport 0.48 130 -2 0 0
wait frames 3
assert !target.hit
input 1 0 0 0 45
wait frames 50
assert player.position.z < -1.0
# Cut through several parents of one tree. The root remains.
teleport -2.65 130 -3.5 0 0
wait frames 5
assert target.subvoxel && target.owner == 2
screenshot
mouse left
wait frames 4
assert !target.hit
screenshot
undo
assert target.owner == 2
redo
assert !target.hit
teleport -2.65 130 -3.5 0 -0.28
wait frames 4
assert target.owner == 2
# Evict the original terrain, then leave the Homeworld and come back.
teleport 1000 130 300 0 0
wait frames 10
wait until stream.cube.local_terrain_ready timeout 1800
surface debug planet desert 12345
assert world.dimension == "planet" && !target.subvoxel
surface debug home
fly on
teleport -2.65 130 -3.5 0 0
wait frames 10
wait until stream.cube.local_terrain_ready timeout 1800
assert !target.hit
teleport 2.84 130 -2 0 0
wait frames 5
assert target.fine.z == -1 && target.owner == 4
save
exit 0
