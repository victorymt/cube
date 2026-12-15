# Normal Homeworld render. Hold a real exact upload, dive, retrace, strafe across the bay.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
weather damage off
weather force clear 0 36000
world time 0.5
fly on
view distance 12
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && render.coverage.live_local > 10 timeout 1800
wait frames 210
screenshot
render lod delay 45
wait until render.coverage.live_held == 1 timeout 300
screenshot
wait until render.coverage.live_held == 0 timeout 300
wait frames 10
screenshot
input 1 0 -1 1 240
repeat 60 {
  wait frames 3
  screenshot
}
input -1 0 1 1 240
repeat 60 {
  wait frames 3
  screenshot
}
view distance 3
teleport 219 83 205 3.141593 -0.10
wait until stream.surface_ready && render.coverage.live_backup > 0 timeout 1800
wait frames 140
input 0 -1 0 1 240
repeat 60 {
  wait frames 3
  screenshot
}
exit 0
