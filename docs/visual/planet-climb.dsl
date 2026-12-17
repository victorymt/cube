# Isolated flat Homeworld. Same equatorial +X face cells as TestCubeSteps.
terrain flat
start
wait until game.screen == "playing" timeout 7200
fly off
teleport -0.60 9.05 0.65 3.141593 0
wait until stream.surface_ready timeout 1800
wait frames 8
wait until player.velocity.y == 0 timeout 180
assert player.position.y >= 8.99 && player.position.y < 9.02
block set -1 9 -1 Basalt
block set -1 10 -1 Basalt
block set -1 11 -1 Basalt
block set -1 12 -1 Basalt
block set 1 9 -1 Wood Lattice
block set 1 10 -1 Wood Lattice
block set 1 11 -1 Wood Lattice
block set 1 12 -1 Wood Lattice
block set 3 9 -1 Stone Stairs

# W alone must stop at the wall. Holding Space catches the rock.
input 1 0 0 0 24
wait until player.input_frames == 0 timeout 90
assert player.position.z >= 0.27 && player.position.z < 0.38 && player.position.y < 9.02
input 1 0 1 0 220
wait until player.position.y > 10.60 timeout 140
assert player.velocity.y > 1 && player.velocity.y < 2.5
let rockSpeed = player.velocity.y
wait until player.position.z < -0.12 timeout 210
assert player.position.y > 12.98 && !camera.inside_solid
input 0 0 0 0 12

# Stack Wood Lattice as a ladder. Climb, descend under control and climb again.
teleport 0.60 9.05 0.30 3.141593 0
wait frames 8
wait until player.velocity.y == 0 timeout 180
input 1 0 1 0 160
wait until player.position.y > 11 timeout 130
assert player.velocity.y > rockSpeed
let rung = player.position.y
input 1 0 -1 0 36
wait until player.position.y < rung - 0.35 timeout 45
assert player.velocity.y > -2 && player.velocity.y < 0
input 1 0 1 0 160
wait until player.position.z < -0.12 timeout 160
assert player.position.y > 12.98 && !camera.inside_solid
input 0 0 0 0 12

# Three treads in each direction with no jump input.
teleport 3 9.05 0.55 3.141593 0
wait frames 8
wait until player.velocity.y == 0 timeout 180
input 1 0 0 0 75
wait until player.position.z < -0.68 timeout 80
assert player.position.y > 9.98 && player.position.y < 10.02
input -1 0 0 0 80
wait until player.position.z > 0.4 timeout 90
assert player.position.y > 8.98 && player.position.y < 9.02 && !camera.inside_solid
exit 0
