terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view distance 5
hud debug off
weather damage off
view first
weather force clear 0 36000
world time 0.5
fly on
surface address 0 128001 153601 10490 0.09 -0.5
wait until stream.surface_ready && stream.cube.available timeout 4800
wait frames 120
cell inspect address 0 128001 153601 -1600
assert !cell.known
screenshot
surface address 0 128001 153601 8774 0.09 -0.35
wait until stream.surface_ready && stream.cube.available timeout 4800
wait frames 80
cell inspect address 0 128001 153601 -1600
wait until cell.known timeout 2400
assert cell.water_volume == 255
assert water.eyes_submerged
screenshot
input 0 0 -1 0 360
wait until player.input_frames == 0 timeout 900
assert water.eyes_submerged
wait until stream.surface_ready timeout 2400
screenshot
surface address 0 128001 153601 8 0.09 -1.1
wait until stream.surface_ready && stream.cube.available timeout 4800
wait frames 80
cell inspect address 0 128001 153601 -1600
assert !cell.known
cell inspect address 0 128001 153601 -10366
wait until cell.known timeout 2400
assert cell.water_volume == 255
assert water.eyes_submerged
screenshot
save
load
wait until game.screen == "playing" timeout 7200
wait until stream.surface_ready && stream.cube.available timeout 4800
wait frames 80
cell inspect address 0 128001 153601 -1600
assert !cell.known
cell inspect address 0 128001 153601 -10366
wait until cell.known timeout 2400
assert cell.water_volume == 255
screenshot
exit 0
