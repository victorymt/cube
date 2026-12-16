# V32 fresh-process recovery, phase 1: create a cube Homeworld edit.
assert game.screen == "start"
start
wait until game.screen == "playing" timeout 7200
wait until world.surface_topology == "cube-grid" timeout 1800
wait until stream.cube.active timeout 1800
# Keep the original edit inside the streaming radius as spawn terrain changes.
fly on
teleport 169 100 297 0 0
wait until stream.surface_ready timeout 1800
cell inspect 169 84 297
wait until cell.known timeout 1800
block set 169 84 297 Glass
save
exit 0
