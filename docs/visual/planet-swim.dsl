# Read the local water level in the deep ocean, then use ordinary movement.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view distance 4
view first
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 163877 189835 10890 0 0
wait until stream.surface_ready && stream.cube.available && water.eyes_submerged timeout 4800
let sea = water.surface_y
let column = player.position
teleport ${column.x} ${sea-1.35} ${column.z} 0 0
wait until stream.surface_ready && water.body_submerged && !water.eyes_submerged timeout 4800
fly off
input 0 0 0 0 30
wait until player.input_frames == 0 timeout 240
assert water.body_submerged && !water.eyes_submerged
assert player.velocity.y > -0.05 && player.velocity.y < 0.05
screenshot
# Dive by looking down and swimming forward, then level out underwater.
look 0 -1.1
let startpoint = player.position
input 1 0 0 0 60
wait until player.input_frames == 0 timeout 300
assert water.eyes_submerged && player.position.y < startpoint.y - 1
assert player.position.z > startpoint.z + 0.6
look 0 0
input 1 0 0 1 45
wait until player.input_frames == 0 timeout 300
assert water.eyes_submerged && player.velocity.z > 3.5
assert player.velocity.y > -0.2 && player.velocity.y < 0.2
screenshot
# Explicit down works without pitching. Release to test buoyancy.
input 0 0 -1 0 30
wait until player.input_frames == 0 timeout 240
assert player.velocity.y < -2 && water.eyes_submerged
input 0 0 0 0 60
wait until player.input_frames == 0 timeout 300
assert player.velocity.y > 0.5 && water.eyes_submerged
# Holding rise should keep the torso in water. Let go and settle.
input 0 0 1 0 110
wait until player.input_frames == 0 timeout 420
assert water.body_submerged && !water.eyes_submerged
input 0 0 0 0 150
wait until player.input_frames == 0 timeout 480
assert !camera.inside_solid && water.body_submerged && !water.eyes_submerged
assert player.position.y > sea - 1.40 && player.position.y < sea - 1.30
assert player.velocity.y > -0.05 && player.velocity.y < 0.05
screenshot
exit 0
