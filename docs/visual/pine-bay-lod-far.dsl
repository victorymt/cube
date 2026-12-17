# Compare three horizon settings above a ridge, then reload a remote bridge over deep water.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 5
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1871 1807 142 2.85 -0.38
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 90
assert render.coverage.far_range == 2048 && render.coverage.far_quality == 2
assert render.coverage.far_missing == 0 && render.coverage.far_built == 0
screenshot
render far 32 1
wait frames 2
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 10
assert render.coverage.far_range == 32 && render.coverage.far_quality == 1
screenshot
render far 32768 3
wait frames 2
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 10
assert render.coverage.far_faces == 63 && render.coverage.far_missing == 0
screenshot
render far 160 2
teleport 91 94 360 0 -0.24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait frames 120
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
teleport 91 177 135 0 -0.34
wait until stream.surface_ready && stream.cube.available timeout 7200
wait frames 100
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert render.coverage.far_edited > 0 && render.coverage.far_missing == 0
assert render.coverage.far_water > 0 && render.coverage.main_solid_triangles > 0
screenshot
save
load
wait until game.screen == "playing" && stream.surface_ready timeout 7200
wait frames 100
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert render.coverage.far_edited > 0 && render.coverage.live_missing == 0
assert render.coverage.far_water > 0 && render.coverage.main_solid_triangles > 0
screenshot
surface address 0 0 0 48 0 -0.55
wait until stream.surface_ready && stream.cube.available timeout 7200
wait frames 100
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert render.coverage.far_missing == 0 && render.coverage.far_draws > 0
screenshot
exit 0
