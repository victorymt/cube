terrain varied
start
view distance 3
fly on
stream wait 600
pause on
weather force clear 1 36000
weather cloud cumulus 0.8 36000
teleport 0 100 0 0 0.12
assert weather.cloud_layers > 0
let home_reference = weather.cloud_reference_y
let home_bottom = weather.cloud_bottom_y
assert home_reference == 80
assert home_bottom > home_reference + 349 && home_bottom <= home_reference + 2200
weather inspect
pause off
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
pause on
teleport 512 220 -128 0 -0.4
assert weather.cloud_reference_y == home_reference
assert weather.cloud_bottom_y == home_bottom
weather inspect
pause off
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert render.coverage.far_missing == 0 && !camera.inside_solid
screenshot
pause on
teleport 513 140 -127 0 0.12
assert weather.cloud_reference_y == home_reference
assert weather.cloud_bottom_y == home_bottom
teleport 0 100 0 0 0.12
assert weather.cloud_bottom_y == home_bottom
surface debug planet temperate 12345
pause on
weather force clear 1 36000
weather cloud cumulus 0.8 36000
teleport 0 100 0 0 0.12
let planet_reference = weather.cloud_reference_y
let planet_bottom = weather.cloud_bottom_y
assert weather.cloud_layers > 0
assert planet_bottom - planet_reference < 110 && planet_bottom - planet_reference > 70
weather inspect
pause off
wait frames 60
screenshot
pause on
teleport 128 180 128 0 -0.4
assert weather.cloud_reference_y == planet_reference
assert weather.cloud_bottom_y == planet_bottom
weather inspect
pause off
wait frames 60
screenshot
pause on
surface debug home
assert world.surface_topology == "cube-grid"
pause on
weather force clear 1 36000
weather cloud cumulus 0.8 36000
teleport 0 100 0 0 0.12
assert weather.cloud_reference_y == home_reference
assert weather.cloud_bottom_y == home_bottom
exit 0
