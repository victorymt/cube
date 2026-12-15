# Pine Bay. Low flight out and back on a fixed patch, without blending.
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
surface address 0 1871 1807 35 0.09 -0.36
wait until stream.surface_ready && stream.cube.available timeout 1800
wait frames 210
render debug lod-adaptive
wait frames 8
input 1 0 0 1 240
repeat 60 {
  wait frames 3
  screenshot
}
input -1 0 0 1 240
repeat 60 {
  wait frames 3
  screenshot
}
exit 0
