terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.37
fly on
surface monument ring 0 6500 7400 -12000 0 750 0
wait frames 36
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
world time 0.50
wait until render.coverage.landscape_shadows > 0 && render.coverage.landscape_monuments > 0 && render.coverage.landscape_triangles > 0 timeout 90
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
world time 0.64
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
world time 0.33
surface monument viaduct 0 2400 5400 -7000 0 -600 0
wait frames 36
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
world time 0.60
wait until render.coverage.landscape_shadows > 0 && render.coverage.landscape_monuments > 0 && render.coverage.landscape_triangles > 0 timeout 90
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
surface address 0 67885 233879 780 -1.58 -0.52
wait frames 36
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
world time 0.34
wait until render.coverage.landscape_shadows > 0 && render.coverage.landscape_triangles > 0 timeout 90
wait frames 38
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
render debug shadow
wait frames 5
screenshot
render debug final
exit 0
