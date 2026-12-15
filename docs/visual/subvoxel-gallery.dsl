# Three-face corner. Keep the platform above the sloping snow.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 6
weather damage off
weather force clear 0 36000
world time 0.40
surface address 0 4095 0 6 0 0
wait until stream.cube.local_terrain_ready timeout 1800
assert render.window_isolated
fly on
teleport -2047.68 176 1604.77 1.570796 0
render subvoxel on
teleport -2040.68 177.2 1604.77 -1.570796 -0.08
wait frames 35
screenshot
render debug albedo
wait frames 3
screenshot
render subvoxel off
wait frames 4
screenshot
# Rebuild at the same anchor and observe the back and exposed roots.
render debug final
teleport -2047.68 176 1604.77 1.570796 0
render subvoxel on
teleport -2054.68 177 1604.77 1.570796 -0.05
wait frames 5
screenshot
teleport -2043 176.2 1609.1 -1.570796 0.11
wait frames 5
screenshot
teleport -2046 175.35 1608.1 -1.57 0.23
wait frames 5
screenshot
# Look down on the projected window opening, including both jambs.
teleport -2049.68 179.5 1600.27 1.570796 -1.31
wait frames 5
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
render subvoxel off
# A second gallery straddles the equatorial coastline on the face edge.
surface address 0 4095 2048 6 0 0
wait until stream.cube.local_terrain_ready timeout 1800
fly on
teleport -2047.68 108 -0.45 1.570796 0
render subvoxel on
teleport -2040.68 109.2 -0.45 -1.570796 -0.08
wait frames 10
screenshot
teleport -2041.68 109.8 2.55 -1.93 -0.19
wait frames 5
screenshot
teleport -2054.68 109 -0.45 1.570796 -0.05
wait frames 5
screenshot
render subvoxel off
wait frames 4
screenshot
assert stream.cube.local_terrain_ready
exit 0
