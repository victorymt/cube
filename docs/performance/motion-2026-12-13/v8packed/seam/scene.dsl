terrain varied
world seed 1234
start
wait until game.screen == "playing" timeout 7200
fly on
view first
hud debug off
world time 0.5
weather force clear 0.0 36000
weather damage off
view distance 12
surface address 0 3 1032 4 0 -1.1
stream profile
cell inspect address 0 3 1032 10
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
cell inspect address 4 4093 1032 10
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
wait until perf.report_written timeout 1800
assert stream.cube.local_terrain_ready
assert render.coverage.main_drawn_sections > 0
screenshot
exit 0
