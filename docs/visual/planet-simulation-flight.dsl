# Same inputs at the same 60 Hz ticks with and without a graphics context.
# Loading may take different numbers of frames. Keep it outside the clock.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view distance 3
weather damage off
weather force clear 0 36000
world time 0.4
wait until debug.simulation_tick == 32 timeout 7200
assert world.surface_topology == "cube-grid" && stream.surface_ready
assert player.velocity.y == 0 && !water.feet_submerged
let home = player.position
input 1 0 0 0 120
assert player.velocity.z > 0 && player.velocity.z < 3
wait until debug.simulation_tick == 52 timeout 1800
assert player.velocity.z > 3.5 && player.velocity.z < 3.9
wait until player.input_frames == 0 timeout 1800
assert player.input_frames == 0 && player.velocity.z > 0
let release = player.position
wait until debug.simulation_tick == 164 timeout 1800
assert player.velocity == vec3(0, 0, 0)
assert player.position.z > release.z + 0.03 && player.position.z < release.z + 0.3
assert player.position.z > home.z + 7.4 && player.position.z < home.z + 7.55
assert player.position.x > home.x + 12.1 && player.position.x < home.x + 12.35

# Sample two different drainage basins, including their actual ground cover.
fly on
pause on
surface address 0 54256 234737 3 0 -1.2
wait until stream.surface_ready timeout 7200
assert world.cube_cell == vec3(0, 54256, 234737)
assert site.available && site.ground == "River Pebbles" && site.ground_y == 927
assert site.catchment > 12000000 && site.slope < 0.42
let basin = site.watershed
cell inspect address 0 54256 234737 928
assert cell.known && cell.block == "Tall Grass" && cell.water_volume == 0
pause off
wait until debug.simulation_tick == 178 timeout 7200
pause on
surface address 0 255978 227551 3 0 -1.2
wait until stream.surface_ready timeout 7200
assert world.cube_cell == vec3(0, 255978, 227551)
assert site.available && site.ground == "Shale" && site.below == "Shale"
assert site.watershed != basin && site.slope > 0.5
cell inspect address 0 255978 227551 1362
assert cell.known && cell.block == "Lichen" && cell.water_volume == 0
pause off
wait until debug.simulation_tick == 187 timeout 7200

# Fly under the projecting limestone lip. The cockpit column alone is clear.
pause on
surface address 0 255953 227549 -502 2.3 0.03
wait until stream.surface_ready timeout 7200
pause off
wait until debug.simulation_tick == 196 timeout 7200
ship begin
wait until debug.simulation_tick == 208 timeout 1800
assert ship.driving && ship.contacts == 0 && ship.waits == 0
ship input 0 0 1 90
wait until debug.simulation_tick == 317 timeout 1800
assert ship.contacts == 1 && ship.waits == 0 && player.velocity.y == 0
assert player.position.y > 869.17 && player.position.y < 869.21
cell inspect address 0 255953 227549 873
assert cell.known && cell.block == "Air"
cell inspect address 0 255955 227546 871
assert cell.known && cell.block == "Limestone"
ship input 0 0 -1 93
wait until debug.simulation_tick == 424 timeout 1800
assert ship.contacts == 1 && !ship.contact && ship.waits == 0
assert player.position.y < 857 && ship.travelled > 15 && !camera.inside_solid
exit 0
