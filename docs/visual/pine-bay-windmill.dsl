# Pine Bay. Return to the same cliff after evicting the coast.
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
surface address 0 1884 1838 36 0.51 0.18
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
screenshot
surface address 0 1850 1793 5 -2.03 .1
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
screenshot
surface address 0 1874 1810 26 .9 .04
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
screenshot
wait frames 60
screenshot
pause on
wait frames 25
screenshot
wait frames 50
screenshot
pause off
weather force strong-wind 1 36000
wait frames 90
screenshot
wait frames 45
screenshot
weather force clear 0 36000
render debug shadow
wait frames 90
screenshot
wait frames 65
screenshot
render debug final
surface address 0 2330 2170 30 0 0
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
screenshot
surface address 0 1874 1810 26 .9 .04
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
assert render.window_isolated
screenshot
exit 0
