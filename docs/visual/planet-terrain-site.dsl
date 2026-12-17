# Match physical site queries to generated ground cover on a river bar and an outcrop.
assert game.screen == "start"
terrain varied
start
wait until game.screen == "playing" timeout 7200
view distance 4
wait until world.surface_topology == "cube-grid" timeout 1800
wait until stream.cube.active timeout 1800
wait until stream.surface_ready timeout 1800
fly on
# Natural surface queries use physical cube cells at both low and high elevations.
pause on
surface address 0 54256 234737 3 0 -1.2
assert world.cube_cell == vec3(0, 54256, 234737)
assert site.available && site.ground == "River Pebbles" && site.ground_y == 927
assert site.catchment > 12000000 && site.slope < 0.42
assert site.moisture >= 0.32 && site.moisture < 0.62
let basin = site.watershed
pause off
cell inspect address 0 54256 234737 928
wait until cell.known timeout 1800
assert cell.block == "Tall Grass" && cell.water_volume == 0
pause on
surface address 0 255978 227551 3 0 -1.2
assert world.cube_cell == vec3(0, 255978, 227551)
assert site.ground == "Shale" && site.below == "Shale"
assert site.watershed != basin && site.slope > 0.5 && site.moisture < 0.54
pause off
cell inspect address 0 255978 227551 1362
wait until cell.known timeout 1800
assert cell.block == "Lichen" && cell.water_volume == 0
exit 0
