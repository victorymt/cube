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
input 1 0 0 1 24
wait until player.input_frames == 0 timeout 90
look 3.14 -0.55
wait until stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0 timeout 600
render debug final
let final_frame = debug.frame + 10
wait until debug.frame >= final_frame timeout 80
screenshot
render debug albedo
let albedo_frame = debug.frame + 10
wait until debug.frame >= albedo_frame timeout 80
screenshot
render debug normal
let normal_frame = debug.frame + 10
wait until debug.frame >= normal_frame timeout 80
screenshot
render debug shadow
let shadow_frame = debug.frame + 10
wait until debug.frame >= shadow_frame timeout 80
screenshot
render debug ao
let ao_frame = debug.frame + 10
wait until debug.frame >= ao_frame timeout 80
screenshot
exit 0
