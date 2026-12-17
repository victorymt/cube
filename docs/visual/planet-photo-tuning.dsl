# Compare only one adjustment at a time, then restore the same shot.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view distance 4
view first
weather damage off
weather force clear 0 36000
world time 0.4
hud debug off
fly on
surface monument ring 0 -1700 2050 -10800 0 4350 0
wait frames 30
wait until !ecology.catchup_pending && stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 5400
let actor = player.position
let entry = camera.position
let original = camera.fov
photo on
photo fov 55
wait frames 15
assert camera.photo && !camera.hud_visible && !camera.inside_solid
assert camera.light == 1 && camera.fog == 0 && camera.exposure == 0
screenshot
wait frames 3
photo light 0.25
wait frames 3
assert camera.light == 0.25 && camera.fog == 0 && camera.exposure == 0
screenshot
wait frames 3
photo neutral
photo fog 0.125
wait frames 3
assert camera.light == 1 && camera.fog == 0.125 && camera.exposure == 0
screenshot
wait frames 3
photo neutral
photo exposure -1
wait frames 3
assert camera.light == 1 && camera.fog == 0 && camera.exposure == -1
screenshot
wait frames 3
photo neutral
wait frames 3
assert camera.fov == 55 && camera.light == 1 && camera.fog == 0 && camera.exposure == 0
assert camera.position.x == entry.x && camera.position.y == entry.y && camera.position.z == entry.z
screenshot
wait frames 3
photo fog 1
photo reset
assert camera.fov == original && camera.fog == 0
photo light 0.5
photo fog 0.25
photo exposure 0.5
photo off
wait until !camera.returning && stream.surface_ready timeout 5400
assert !camera.photo && camera.hud_visible && !game.paused
assert camera.light == 1 && camera.fog == 0 && camera.exposure == 0
assert player.position.x == actor.x && player.position.y == actor.y && player.position.z == actor.z
photo on
assert camera.light == 1 && camera.fog == 0 && camera.exposure == 0
photo off
exit 0
