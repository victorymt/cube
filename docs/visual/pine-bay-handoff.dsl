# Pine Bay. Fly toward the far bank through several changes of tree detail.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 12
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 150
input 1 0 0 1 300
repeat 72 {
  wait frames 3
  screenshot
}
exit 0
