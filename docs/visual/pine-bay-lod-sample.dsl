# Pine Bay. Compare the old view, reference, forced steps, then adaptive surface.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
weather damage off
weather force clear 0 36000
world time 0.5
fly on
view distance 12
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 210
screenshot
render debug lod-reference
wait frames 3
screenshot
render debug lod-depth
wait frames 3
screenshot
render debug lod-material
wait frames 3
screenshot
render debug lod-root
wait frames 3
screenshot
render debug lod-owner
wait frames 3
screenshot
render debug lod-reference
wait frames 3
screenshot
render debug lod-2
wait frames 3
screenshot
render debug lod-4
wait frames 3
screenshot
render debug lod-8
wait frames 3
screenshot
render debug lod-adaptive
wait frames 3
screenshot
render debug lod-adaptive-depth
wait frames 3
screenshot
render debug lod-adaptive-material
wait frames 3
screenshot
render debug lod-adaptive-root
wait frames 3
screenshot
render debug lod-adaptive-owner
wait frames 3
screenshot
render debug lod-level
wait frames 3
screenshot
render debug final
wait frames 3
exit 0
