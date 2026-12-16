terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 5
weather damage off
hud debug off
weather force clear 0 36000
world time 0.5
fly on
teleport 0 16379 0 0 -1.1
wait frames 120
wait until stream.surface_ready && render.coverage.far_pending == 0 timeout 3600
screenshot
input 0 0 1 0 180
wait until player.input_frames == 0 timeout 240
assert player.position.y > 16386
screenshot
input 0 0 -1 0 210
wait until player.input_frames == 0 timeout 300
assert player.position.y < 16382
assert stream.surface_ready
screenshot
teleport 0 50000 0 0 -1.1
wait frames 100
wait until render.coverage.far_pending == 0 timeout 3600
assert stream.cube.admitted == 0 && stream.surface_ready
screenshot
input 1 0 1 0 180
wait until player.input_frames == 0 timeout 240
assert player.position.y > 50003 && player.position.z > 2
screenshot
teleport 2048 16394 0 0 -1.1
wait frames 12
wait until stream.cube.ready > 0 timeout 1200
input 0 0 -1 0 300
wait until player.input_frames == 0 timeout 400
assert player.position.y < 16382
assert stream.surface_ready
wait until render.coverage.far_pending == 0 timeout 3600
screenshot
exit 0
