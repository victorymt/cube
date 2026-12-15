terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 12
weather damage off
weather force clear 0 36000
world time 0.5
fly on
landform find river 4096
assert landform.found
let river = landform.position
teleport ${river.x} 214 ${river.z} 0 -0.64
stream wait 1800
landform inspect
assert landform.kind == "river"
assert landform.has_water
wait frames 180
screenshot
teleport ${river.x} 214 ${river.z} 1.57 -0.64
wait frames 180
screenshot
teleport ${river.x} 214 ${river.z} 3.14 -0.64
wait frames 180
screenshot
teleport ${river.x} 214 ${river.z} 4.71 -0.64
wait frames 180
screenshot
exit 0
