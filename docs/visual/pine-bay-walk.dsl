# Homeworld, north woods to headland. Angles in radians, heights above terrain.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 8
weather damage off
weather force clear 0 36000
world time 0.5
surface address 0 1880 1766 2 3.14 -0.08
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until player.velocity.y == 0 timeout 300
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let warm = debug.frame + 120
wait until debug.frame >= warm timeout 180
let origin = player.position
screenshot
input 1 0 0 1 600
wait until player.position.z < origin.z - 46 timeout 610
input 0 0 0 0 8
wait until player.input_frames == 0 timeout 60
assert player.position.z < origin.z - 46
look 3.14 -0.4
screenshot
exit 0
