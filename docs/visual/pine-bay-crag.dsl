# Pine Bay. Visit the natural shelf, leave the area and return to the same rock.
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
teleport 219 85 258 3.141593 -0.4
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
screenshot
teleport 219 93 269 3.141593 -0.56
wait frames 30
screenshot
teleport 219 85 258 3.141593 -0.4
world time 0.32
wait frames 60
screenshot
world time 0.45
render debug shadow
wait frames 30
screenshot
block set 219 82 253 Air
cell inspect address 0 1875 1847 82
assert cell.known && cell.block == "Air"
wait frames 31
screenshot
undo
cell inspect address 0 1875 1847 82
assert cell.known && cell.block == "Shale"
wait frames 30
screenshot
render debug final
weather force heavy-rain 0.9 36000
wait frames 100
screenshot
weather force clear 0 36000
world time 0.5
surface address 0 2330 2170 30 0 0
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
screenshot
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport 219 85 258 3.141593 -0.4
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
screenshot
# Move out to sea to check a shared mesh straddling the waterline.
teleport 219 82 246 3.141593 -0.45
wait frames 30
screenshot
render rock lod final 217.5 79.5 240 3 1
wait frames 31
screenshot
teleport 219 78 246 3.141593 0.22
wait frames 30
screenshot
render rock off
screenshot
exit 0
