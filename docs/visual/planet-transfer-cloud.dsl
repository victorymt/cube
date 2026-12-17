# Follow 70% cumulus into orbit and back, with no HUD over the ice and sea.
# Only the initial placement uses debug motion.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
hud visible off
weather force clear 0 36000
weather cloud cumulus 0.70 36000
world time 0.4
fly on
teleport 336623.0625 394000 183695.8125 0 -1.45
wait frames 60
wait until stream.surface_ready && render.coverage.far_pending == 0 timeout 4200
ship begin
view first
look 0 -1.45
let base = player.position
wait frames 10
screenshot
ship cruise 0
ship input 0 0 1 600
wait until player.position.y > 398000 || world.dimension == "space" timeout 700
assert world.dimension == "home" && render.coverage.far_faces == 63
assert render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
wait until world.dimension == "space" timeout 420
assert ship.driving && ship.input_frames == 0
screenshot
status
ui key e
wait frames 8
screenshot
wait frames 95
screenshot
wait frames 73
screenshot
wait until world.dimension == "home" timeout 480
assert ship.driving && ship.speed == 0 && ship.input_frames == 0
assert player.position.y == 396000 && player.position.x == base.x && player.position.z == base.z
screenshot
wait frames 30
screenshot
exit 0
