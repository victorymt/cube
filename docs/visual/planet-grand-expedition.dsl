# One ship, one flight from the forest through the mountains and ring to orbit and home.
# At stationary viewpoints a second capture checks the same geometry in clay mode.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
hud visible off
weather force clear 0 36000
weather cloud cumulus 0.55 36000
world time 0.4
wait frames 30
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 60
assert !camera.inside_solid && player.velocity.y == 0
assert !water.feet_submerged && !water.eyes_submerged
assert world.monument_kind == "ring" && world.monument_local.z < -17000
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
let home = player.position
let startPoint = world.monument_local
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
input 1 0 0 0 120
wait until player.input_frames == 0 || camera.inside_solid timeout 320
assert !camera.inside_solid
assert world.monument_local.z > startPoint.z + 7
let ground = player.position.y
screenshot
ui key 0
look -2.93996 -0.34
wait frames 12
render pick 640 360
screenshot
mouse right
wait frames 15
screenshot
assert ship.docked
mouse right
wait frames 12
assert ship.driving && !ship.docked
look 0.725232 0.12
view third
ship cruise 0
ship input 0 0 1 160
wait frames 90
screenshot
wait frames 72
ship brake
wait until ship.speed == 0 timeout 500
screenshot
let pad = player.position
view first
# Cruise below the cumulus layer to the detached rock. Each leg brakes
# against its own live odometer reading, regardless of terrain streaming.
look 0.37696484 0.265
let climbStart = ship.travelled
ship cruise 280
wait until ship.travelled >= climbStart + 1870 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
wait until ship.travelled + ship.braking_distance >= climbStart + 4349 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
look delta 0 -0.265
wait frames 8
screenshot
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert player.position.y < weather.cloud_bottom_y
let shoreStart = ship.travelled
ship cruise 280
wait until ship.travelled >= shoreStart + 2900 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until ship.travelled >= shoreStart + 5100 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until ship.travelled + ship.braking_distance >= shoreStart + 6798.95 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert player.position.y > 1600 && player.position.y < 1660
# Confirm the ground, passage, overhang and air above in one physical column.
cell inspect address 2 106581 200803 921
assert cell.known && cell.block == "Stone"
cell inspect address 2 106581 200803 1630
assert cell.known && cell.block == "Air"
cell inspect address 2 106581 200803 2185
assert cell.known && cell.block == "Air"
cell inspect address 2 106581 200803 2186
assert cell.known && cell.block == "Stone"
cell inspect address 2 106581 200803 2932
assert cell.known && cell.block == "Stone"
cell inspect address 2 106581 200803 2933
assert cell.known && cell.block == "Air"
screenshot
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
look delta 0 1.27
wait frames 10
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
look 1.390311 0
wait frames 10
screenshot

# Leave the overhang on the valley side. Look back below the island, then above it.
let exitStart = ship.travelled
ship cruise 280
wait until ship.travelled + ship.braking_distance >= exitStart + 1818.2 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
look delta 3.141593 0.476
wait frames 16
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
look 1.403793 0.8825875
let cloudStart = ship.travelled
ship cruise 280
wait until ship.travelled >= cloudStart + 1180 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until ship.travelled + ship.braking_distance >= cloudStart + 2485.81 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert player.position.y > 3500 && player.position.y < 3600
look delta 3.141593 -1.1705875
wait frames 22
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4

# Descend to the entrance of the gorge on the west side of the peak.
look 0.7432216 -0.430396
let valleyStart = ship.travelled
ship cruise 280
wait until ship.travelled >= valleyStart + 3510 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until ship.travelled + ship.braking_distance >= valleyStart + 4457.96 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert player.position.y > 1660 && player.position.y < 1720
cell inspect address 2 102861 195547 1434
assert cell.known && cell.block == "Slate"
look delta 0 1.255
wait frames 24
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4

# Follow the dry gorge between two spurs. The flight path bends upward
# with the bed. Keep the walls above the ship until the turn at the lip.
look 1.4573499 0.42139553
let gorgeStart = ship.travelled
ship cruise 280
wait until ship.travelled + ship.braking_distance >= gorgeStart + 780 || ship.contacts > 0 || ship.waits > 0 timeout 1200
ship brake
wait until ship.travelled > gorgeStart + 535 || !ship.braking timeout 480
assert ship.speed > 110 && ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot
wait until !ship.braking && ship.speed == 0 timeout 900
assert player.position.y > 1990 && player.position.y < 2030
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
# Check the loaded floor and open passage. The distant shoulders are
# sampled directly in test_terrain_cube as they exceed the streaming radius.
cell inspect address 2 102313 195212 1816
assert cell.known && cell.block == "Slate"
cell inspect address 2 102313 195212 2012
assert cell.known && cell.block == "Air"
look delta 3.141593 -0.82
wait frames 16
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
look 1.465249 1.1549493
let throatStart = ship.travelled
ship cruise 280
wait until ship.travelled + ship.braking_distance >= throatStart + 1580 || ship.contacts > 0 || ship.waits > 0 timeout 1200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
assert player.position.y > 3440 && player.position.y < 3480
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert ship.travelled > gorgeStart + 2350 && ship.travelled < gorgeStart + 2390
cell inspect address 2 101831 194922 3248
assert cell.known && cell.block == "Slate"
look delta 3.141593 -2.14
wait frames 16
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4

# Cross the shoulder to rejoin the original bearing above the summit.
look 2.5630654 1.23664718
let summitStart = ship.travelled
ship cruise 280
wait until ship.travelled >= summitStart + 3000 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until ship.travelled + ship.braking_distance >= summitStart + 3861 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
look 5.140383 -1.197279
wait frames 18
assert player.position.y > 7060 && player.position.y < 7160
# The summit is bare slate. Check the snow on its shoulder as well.
cell inspect address 2 100856 195630 5834
assert cell.known && cell.block == "Slate"
cell inspect address 2 100798 195709 5735
assert cell.known && cell.block == "Snow"
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4

# Hold the final bearing through the ring.
look 0.85270056 -0.0395861
wait frames 20
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
let ridgeStart = ship.travelled
ship cruise 240
wait until ship.travelled >= ridgeStart + 2630 || ship.waits > 0 || ship.contacts > 0 timeout 2400
screenshot
wait until world.monument_local.z >= 0 || ship.contacts > 0 || ship.waits > 0 timeout 3200
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
assert world.monument_local.x > -20 && world.monument_local.x < 20
assert world.monument_local.y > 5200 && world.monument_local.y < 5800
screenshot
wait until world.monument_local.z > 3178 timeout 1650
ship brake
wait until !ship.braking && ship.speed == 0 timeout 450
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
assert world.monument_key == 1565584381 && world.monument_local.z > 3600 && world.monument_local.z < 3760
assert ship.waits == 0 && ship.contacts == 0 && ship.travelled > 34000
let reverseStart = world.monument_local
look monument ring 0 0 5500 0
wait frames 24
assert world.monument_local == reverseStart
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
look monument ring 0 -2200 3740 -1650
ship cruise 172
repeat 4 {
    wait frames 376
    assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && !camera.inside_solid
    screenshot
}
assert world.monument_local.z > -450 && world.monument_local.z < 450
wait until world.monument_local.z < -1210 || ship.contact timeout 1900
ship brake
wait until ship.speed == 0 timeout 600
look monument ring 0 -3120 6 -741
wait frames 32
screenshot
assert world.monument_local.z < -1400 && world.monument_local.z > -1560
assert ship.contacts == 0 && ship.waits == 0
look monument ring 0 -3120 32 -1600
ship cruise 160
repeat 4 {
    wait frames 285
    assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && !camera.inside_solid
    screenshot
}
wait until world.monument_local.y < 80 + ship.braking_distance || ship.contact timeout 1100
ship brake
wait until ship.speed == 0 timeout 520
look monument ring 0 -3120 12 -741
wait frames 30
screenshot
assert world.monument_local.y > 70 && world.monument_local.y < 100
assert ship.contacts == 0 && ship.waits == 0
look monument ring 0 -3120 13 -741
ship cruise 64
repeat 3 {
    wait frames 207
    assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && !camera.inside_solid
    screenshot
}
wait until world.monument_local.z > -741 - ship.braking_distance || ship.contact timeout 520
ship brake
wait until ship.speed == 0 timeout 260
look monument ring 0 -3120 19 -440
wait frames 32
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
assert ship.contacts == 0 && ship.waits == 0 && world.monument_local.y > 5 && world.monument_local.y < 18
ship cruise 0
ship input 0 0 -0.06 180
wait until ship.contacts > 0 || ship.input_frames == 0 timeout 270
ship brake
wait until !ship.braking && ship.speed == 0 timeout 180
look monument ring 0 -3120 14 -440
wait frames 18
screenshot
assert world.monument_local.y >= 0 && world.monument_local.y < 0.12
assert ship.contacts == 1 && ship.waits == 0 && ship.travelled > 44000
ship exit
wait frames 22
screenshot
assert ship.docked && !ship.driving && !camera.inside_solid
assert target.block == "Spaceship"
input -1 0 0 0 175
wait until player.input_frames == 0 timeout 280
wait frames 16
assert ship.dock_distance > 12 && !camera.inside_solid
screenshot
look monument ring 0 -3120 14 -1010
wait frames 100
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
look monument ring 0 -3120 0 -741
input 1 0 0 0 200
wait until ship.dock_distance < 4 || player.input_frames == 0 timeout 260
input scripted
wait frames 14
screenshot
assert ship.dock_distance < 5 && target.block == "Spaceship"
mouse right
wait frames 15
assert ship.driving && !ship.docked
view third
look monument ring 0 -3120 22 -2500
ship cruise 42
wait until world.monument_local.z < -1170 || ship.contact timeout 850
screenshot
ship brake
wait until ship.speed == 0 timeout 190
screenshot
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid && ship.speed == 0
assert world.monument_local.z < -1170
assert ship.fuel > 52

# Keep the same sky for the round trip. The ship leaves the dock under its own power.
weather force clear 0 36000
weather cloud cumulus 0.55 36000
let launch = player.position
assert world.monument_key == 1565584381
look monument ring 0 0 4400 0
wait frames 6
screenshot
ship cruise 0
repeat 6 {
    ship input 0 0 1 600
    wait until ship.input_frames == 0 timeout 680
    assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
    look monument ring 0 0 4400 0
    wait frames 2
    screenshot
}
assert player.position.y > 30000 && stream.cube.admitted == 0
look 0 -1.45
view first
repeat 3 {
    repeat 3 {
        ship input 0 0 1 600
        wait until ship.input_frames == 0 timeout 680
        assert world.dimension == "home" && !camera.inside_solid
    }
    screenshot
}
ship brake
wait until !ship.braking timeout 900
assert ship.speed == 0 && player.position.y > 285000 && player.position.y < 380000
assert ship.contacts == 0 && ship.waits == 0 && stream.cube.admitted == 0
assert render.coverage.far_faces == 63 && render.coverage.far_missing == 0
wait until render.coverage.far_pending == 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
ship cruise 0
repeat 4 {
    repeat 2 {
        ship input 0 0 -1 600
        wait until ship.input_frames == 0 timeout 680
    }
    assert player.position.y > 50000 && !camera.inside_solid
    screenshot
}
repeat 11 {
    ship input 0 0 -1 600
    wait until ship.input_frames == 0 || player.position.y < 4500 timeout 680
}
ship brake
wait until !ship.braking timeout 900
assert ship.speed == 0 && player.position.y < 4500 && player.position.y > 3000
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
view third
look monument ring 0 0 4400 0
wait until stream.surface_ready && stream.cube.ready > 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert world.monument_key == 1565584381 && world.monument_kind == "ring"
assert player.position.x == launch.x && player.position.z == launch.z
assert ship.fuel > 5 && ship.travelled > 590000 && render.coverage.monument_parts > 0
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot

# Return on the great-circle heading to the forest clearing. The
# camera and thrust are transported with the local horizon as we fly.
let outbound = ship.travelled
view first
look -2.430504 -0.118
ship cruise 280
repeat 7 {
    wait frames 600
    assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
    assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
    screenshot
}
# Allow terrain streaming to take several debug frames per physics step.
wait until ship.travelled > outbound + 21030 || ship.contacts > 0 || ship.waits > 0 timeout 7200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
screenshot
assert ship.contacts == 0 && ship.waits == 0 && ship.travelled > outbound + 21000

# Slow approach. In this clearing one unit of longitude spans 0.543 m.
# Correct the last few metres against the recorded take-off point.
look at ${player.position.x + (pad.x - player.position.x) * 0.543} ${player.position.y + 1.62} ${pad.z}
ship cruise 12
wait until (player.position.x - pad.x)*(player.position.x - pad.x)*0.295 + (player.position.z - pad.z)*(player.position.z - pad.z) < (ship.braking_distance + 0.12)*(ship.braking_distance + 0.12) || ship.contact timeout 1800
ship brake
wait until !ship.braking && ship.speed == 0 timeout 720
look 0.725232 -1.4
screenshot
assert ship.contacts == 0 && ship.waits == 0
assert player.position.x > pad.x - 1 && player.position.x < pad.x + 1
assert player.position.z > pad.z - 1 && player.position.z < pad.z + 1
ship cruise 0
ship input 0 0 -1 600
wait until player.position.y < home.y + 55 + ship.braking_distance || ship.contact timeout 2400
ship brake
wait until !ship.braking && ship.speed == 0 timeout 2400
wait until stream.surface_ready && stream.cube.ready > 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
screenshot

# Settle over the clearing, then lower the hull onto the same terrain.
view third
look -2.93996 -0.34
ship cruise 0
ship input 0 0 -0.1 300
wait until player.position.y < home.y + 13 + ship.braking_distance || ship.contact timeout 1800
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1200
screenshot
assert ship.contacts == 0 && ship.waits == 0
ship cruise 0
ship input 0 0 -0.025 300
wait until ship.contact || ship.input_frames == 0 timeout 1200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 420
wait frames 10
screenshot
assert ship.contacts == 1 && ship.waits == 0
ship exit
wait frames 30
screenshot
assert ship.docked && !ship.driving && !camera.inside_solid
view first
look at ${player.position.x + (home.x - player.position.x) * 0.543} ${home.y + 1.62} ${home.z}
input 1 0 0 0 180
wait until (player.position.x - home.x)*(player.position.x - home.x) + (player.position.z - home.z)*(player.position.z - home.z) < 0.50 || player.input_frames == 0 timeout 230
input scripted
look 0.725232 0.106848
wait frames 100
assert ship.docked && !ship.driving && !camera.inside_solid
assert !water.feet_submerged && !water.eyes_submerged && player.velocity.y == 0
assert ship.fuel > 1 && ship.waits == 0 && ship.contacts == 1
assert player.position.x > home.x - 1 && player.position.x < home.x + 1
assert player.position.z > home.z - 1 && player.position.z < home.z + 1
assert player.position.y > home.y - 0.1 && player.position.y < home.y + 0.1
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && !camera.inside_solid
screenshot
render debug final
wait frames 4
save
exit 0
