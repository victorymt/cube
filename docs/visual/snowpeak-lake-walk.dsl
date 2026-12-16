# Snowpeak Lake. Run with --interactive to explore from the shore.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 12
weather force clear 0 36000
world time 0.5
fly on
surface address 2 3785 3919 5 -1.21 0.16
wait frames 120
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 5400
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 5400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
fly off
wait frames 75
wait until player.velocity.y == 0 && stream.surface_ready timeout 2400
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 2400
assert player.position.y >= 163 && player.position.y <= 165
input manual
assert player.manual_input
