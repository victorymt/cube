# Static survey of one archipelago. For the flight and touchdown use planet-shelf-flight.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
hud visible off

# Across the fault, just above the coast
teleport -125241.734375 2450 -77300.000000 3.141593 0.248
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 12
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final

# Approach from the eastern side
teleport -121680 3110 -80482.914062 -1.570796 0.04
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 12
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final

# Canted view of the upper basin
teleport -128750 4960 -81800 1.17 -0.53
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 12
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final

# The keel from the existing underpass
surface address 0 253291 224888 1248 0 1.01
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 12
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final

# The landing terrace
surface address 0 253291 224888 2566 2.45 0.12
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 12
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
exit 0
