# V30 fresh-process recovery, phase 2: restore the saved surface policy.
assert game.screen == "start"
start
wait until game.screen == "playing" timeout 7200
load
wait until world.surface_topology == "cube-grid" timeout 1800
wait until stream.cube.active timeout 1800
wait until stream.surface_ready timeout 1800
cell inspect 169 84 297
wait until cell.known timeout 1800
assert cell.block == "Glass"
block set 169 84 297 Dirt
assert world.surface_topology == "cube-grid"
exit 0
