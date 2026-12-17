# Pine Bay. Compare the rock and its reflection against open water.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
assert render.window_isolated
hud debug off
view first
view distance 8
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
teleport 219 81 246 3.141593 -0.10
wait frames 150
screenshot
# Capture adjacent frames at each toggle, with 48 frames of wave motion in between.
render rock lod final 217.5 81.0 236 3 1
screenshot
wait frames 48
screenshot
render rock off
screenshot
weather force heavy-rain 0.9 36000
wait frames 130
screenshot
# Look down across the natural shelf and shallows from the headland replay.
weather force clear 0 36000
surface address 0 152662 130103 4 3.141593 -0.4
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport -27245.2188 93 1232.7144 3.141593 -0.56
wait frames 150
wait until stream.cube.visual_ready && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
screenshot
# Return to the original open-water camera before starting the sunset interval.
teleport 219 82 240 3.141593 -0.07
wait frames 1
wait until stream.cube.visual_ready && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
world time 0.74
wait frames 120
screenshot
exit 0
