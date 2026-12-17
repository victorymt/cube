# Cross a single 64-cell boundary. Leave the eastern strip of the active
# neighbourhood behind, age the western side, then fly back under live input.
terrain flat
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
wait until debug.simulation_tick == 32 timeout 7200
assert stream.surface_ready && !ecology.catchup_pending
fly on
look 0 0
let home = ecology.region_x
let lane = ecology.region_z
input 0 1 0 0 16
wait until player.input_frames == 0 timeout 600
wait frames 2
assert ecology.region_x == home - 1 && ecology.region_z == lane
evolution advance 192
wait until !ecology.catchup_pending timeout 600
wait frames 2

# Pause as a control. A zero-step frame alone cannot diagnose ecological lag.
pause on
wait frames 2
let frozen = debug.simulation_tick
wait frames 2
assert debug.simulation_tick == frozen
pause off
wait frames 2
assert debug.simulation_tick > frozen
input 0 -1 0 0 30
wait until player.input_frames == 0 && !ecology.catchup_pending timeout 600
assert ecology.region_x == home && ecology.region_z == lane
assert ecology.failed_admissions == 0
wait frames 2
exit 0
