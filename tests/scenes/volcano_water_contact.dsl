# Both basins use distinct cube cells for each wall, vent and water parcel.
# The old equator site mapped the north wall onto the vent.
terrain flat
start
view distance 5
fly on
teleport 1285 14 8 1.570796 -0.25
stream wait 1800
pause on
# Contain a small lava parcel, then expose one face to a finite water pool.
block set 1308 9 8 Stone
block set 1310 9 8 Stone
block set 1309 9 7 Stone
block set 1309 9 9 Stone
block set 1309 10 8 Stone
block set 1311 9 8 Stone
block set 1310 9 7 Stone
block set 1310 9 9 Stone
block set 1310 10 8 Stone
geology force eruption 1 120
assert geology.position.x == 1309 && geology.position.y == 9
let vent = geology.id
geology step 60
geology step 1
geology stop ${vent}
assert geology.supplied == 0.125
block set 1310 9 8 Air
fluid set 1310 9 8 255
fluid step 5
geology step 1
assert geology.evaporated_units > 0 && geology.reservoir_units == 0
teleport 1310.1 9.01 8.1 0 0
assert fluid.volume + geology.evaporated_units == 255
let saved_water = fluid.volume
let saved_evaporated = geology.evaporated_units
teleport 1309.1 9.01 8.1 0 0
let saved_heat = geology.cell_temperature
let saved_credit = geology.cell_contact_credit
assert saved_credit > 0 && geology.cell_steam > 0
save
geology step 8
let expected_heat = geology.cell_temperature
let expected_evaporated = geology.evaporated_units
load
stream wait 1800
fluid inspect 1310 9 8
assert fluid.inspect_volume == saved_water
assert geology.cell_temperature == saved_heat
assert geology.cell_contact_credit == saved_credit
assert geology.cell_steam == 0
assert geology.evaporated_units == saved_evaporated
geology step 8
assert geology.cell_temperature == expected_heat
assert geology.evaporated_units == expected_evaporated
teleport 1310.1 9.01 8.1 0 0
assert fluid.volume + geology.evaporated_units == 255
# An unloaded vent parks both heat and reaction progress, with no catch-up.
block set 1309 10 8 Air
teleport 1309.5 11.3 10 0 -1.1
look at 1309.5 9.5 8.5
world time 0.5
weather force clear 0 36000
pause off
let draw_1309 = debug.frame + 4
wait until debug.frame >= draw_1309 timeout 30
screenshot
wait until debug.frame > draw_1309 timeout 30
pause on
teleport 1309.1 9.01 8.1 0 0
let parked_heat = geology.cell_temperature
let parked_credit = geology.cell_contact_credit
let parked_water = geology.evaporated_units
teleport 2124 14 8 0 0
stream wait 1800
geology step 20
assert !geology.active && geology.evaporated_units == parked_water
teleport 1309.1 9.01 8.1 0 0
stream wait 1800
assert geology.cell_temperature == parked_heat
assert geology.cell_contact_credit == parked_credit
geology step 24000
assert geology.volume_error == 0
assert geology.energy_error > -0.01 && geology.energy_error < 0.01
assert geology.cell_liquid == 0 && geology.cell_volume == 0.125
assert geology.cell_collision_height == 0.125
teleport 1310.1 9.01 8.1 0 0
assert fluid.volume > 0 && fluid.volume + geology.evaporated_units == 255
save
load
stream wait 1800
assert fluid.volume + geology.evaporated_units == 255
# A sealed lava basin receives four water units on its full top face.
# Keep the side wall: hot lava now stays mobile long enough to escape through it.
teleport 1317 14 8 1.570796 -0.25
stream wait 1800
block set 1340 9 8 Stone
block set 1342 9 8 Stone
block set 1341 9 7 Stone
block set 1341 9 9 Stone
block set 1341 10 8 Stone
block set 1343 9 8 Stone
block set 1342 9 7 Stone
block set 1342 9 9 Stone
geology force eruption 1 120
teleport 1333 14 8 1.570796 -0.25
let full_vent = geology.id
assert geology.position.x == 1341
geology step 68
geology stop ${full_vent}
teleport 1341.1 9.01 8.1 0 0
assert geology.cell_volume == 1
block set 1341 10 8 Air
fluid set 1341 10 8 4
let evaporated_before = geology.evaporated_units
geology step 5
assert geology.cell_steam > 0
teleport 1341.5 11.3 10 0 -1.1
look at 1341.5 9.5 8.5
world time 0.5
weather force clear 0 36000
pause off
let draw_1341 = debug.frame + 4
wait until debug.frame >= draw_1341 timeout 30
screenshot
wait until debug.frame > draw_1341 timeout 30
pause on
geology step 24000
teleport 1341.1 10.01 8.1 0 0
assert fluid.volume == 0
assert geology.evaporated_units == evaporated_before + 4
assert geology.solidified >= 1 && geology.volume_error == 0
assert geology.energy_error > -0.01 && geology.energy_error < 0.01
teleport 1341.1 9.01 8.1 0 0
assert geology.cell_volume == 0 && geology.cell_collision_height == 1
save
load
stream wait 1800
assert geology.cell_collision_height == 1
exit 0
