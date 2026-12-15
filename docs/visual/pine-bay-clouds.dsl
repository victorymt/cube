# Pine Bay. Hold each cloud deck fixed across the shore and the headland.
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
teleport 219 81 246 3.141593 0.1
weather cloud cumulus 0.8 36000
wait frames 180
weather inspect
screenshot
surface address 0 1871 1807 2 2.85 0.1
wait until stream.surface_ready && stream.cube.available timeout 1800
wait frames 100
weather inspect
screenshot
weather cloud clear
weather force heavy-rain 0.9 36000
wait frames 180
weather inspect
screenshot
teleport 219 81 246 3.141593 0.1
wait frames 100
weather inspect
screenshot
exit 0
