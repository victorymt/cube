terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
surface address 0 255953 227549 -502 2.3 0.03
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 32
ship begin
view third
wait frames 12
screenshot
ship input 0 0 1 90
wait frames 108
assert !camera.inside_solid && player.velocity.y == 0
# The wider hull meets a projecting ledge before the cockpit hits the crown.
cell inspect address 0 255953 227549 873
assert cell.known && cell.block == "Air"
cell inspect address 0 255955 227546 871
assert cell.known && cell.block == "Limestone"
assert player.position.y > 869.17 && player.position.y < 869.21
screenshot
ship input 0 0 -1 93
wait frames 100
assert player.position.y < 857
assert !camera.inside_solid
screenshot
exit 0
