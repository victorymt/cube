start
wait until game.screen == "playing" timeout 7200
load
fly on
hud debug off
view first
wait until stream.cube.local_terrain_ready timeout 1800
wait frames 5
assert target.owner == 4 && target.fine.z == -1
teleport -2.65 130 -3.5 0 0
wait frames 5
assert !target.hit
screenshot
teleport -2.65 130 -3.5 0 -0.28
wait frames 4
assert target.owner == 2
teleport 4.17 130 -1.8 0 0
wait frames 4
assert target.block == "Glass" && !target.subvoxel
# Land under normal gravity. Cross the old sill and stay on the platform.
fly off
teleport 4.17 131 -1.8 0 0
wait frames 45
assert player.position.y > 129.99 && player.position.y < 130.01
input 1 0 0 0 42
wait until player.input_frames == 0 timeout 120
assert player.position.z > 0.6 && player.position.y > 129.99
fly on
teleport 0 131 -8 0 -0.12
wait frames 6
screenshot
# Terrain in front must win. Deleting the gallery preserves the terrain undo.
teleport 3.01 130 -4 0 0
wait frames 4
assert target.owner == 4
let jamb = target.distance
block set 3 131 -2 Stone
wait frames 4
assert target.block == "Stone" && !target.subvoxel && target.distance < jamb
render subvoxel carve 21 0 -2 24 4 2
render subvoxel off
undo
wait frames 4
assert !target.hit
exit 0
