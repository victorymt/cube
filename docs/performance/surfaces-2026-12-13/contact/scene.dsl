terrain varied
world seed 1448040515
start
surface debug planet desert 1234
fly on
view first
world time 0.5
weather force clear 0 36000
teleport 161 94 0 1.570796 -0.25
stream wait 1200
pause on
geology force eruption 1 120
assert geology.position.y == 89
let vent = geology.id
fluid set 184 89 0 255
fluid inspect 184 89 0
assert fluid.inspect_volume == 255
geology step 61
geology stop ${vent}
geology step 1
teleport 185.1 89.01 0.1 0 0
geology inspect
assert geology.cell_contact_credit > 0 && geology.cell_temperature > 373
teleport 185.5 89.7 2.5 0 0
look at 185 89 0.5
pause off
let resume_frame = debug.frame + 2
wait until debug.frame >= resume_frame timeout 10
screenshot
stream profile
wait until perf.report_written timeout 1800

exit 0
