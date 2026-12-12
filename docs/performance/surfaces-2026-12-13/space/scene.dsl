terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
fly on
view first
view distance 8
weather damage off
surface debug planet temperate 1234
assert world.dimension == "planet" && world.surface_topology == "legacy-map"
fly on
landform find river 8192
assert landform.found
let river = landform.position
teleport ${river.x} ${river.y + 14} ${river.z} 0 -0.5
stream wait 1200
world time 0.5
weather force clear 0 36000
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
screenshot
teleport 0 1000 0 0 0
ship begin
wait until world.dimension == "space" timeout 600
assert world.surface_topology == "none"
stream profile
wait until perf.report_written timeout 1800
assert world.dimension == "space"
screenshot

exit 0
