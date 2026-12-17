# Latch each shot to a simulation tick before entering photo mode.
# This keeps water and wind in phase when streaming times vary.
# Reject late arrivals so a second run cannot silently drift.
# The six-second reels visit these locations. Here the camera travels about
# half a pixel at the subject between adjacent stills. Keep the lens fixed.
# Wait for the ground after each lateral move while photo mode holds the clock.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
weather force clear 0 36000
hud debug off
fly on
hud visible off

# 01-04. Mountain shoulders and the ring skyline.
surface monument ring 0 -1700 2050 -10800 0 4350 0
# The initial weather fades over several seconds. Let the old deck clear.
wait frames 740
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
wait until stream.chunks.simulation_tick >= 800 timeout 3600
assert stream.chunks.simulation_tick <= 801 && stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0
world time 0.405
photo on
photo fov 70
wait frames 18
wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
screenshot
repeat 3 {
    photo move 6 0 0
    wait frames 5
    assert !camera.inside_solid && camera.photo && camera.fov == 70
    wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
    screenshot
}
photo off
wait frames 12
wait until !camera.returning && stream.surface_ready timeout 7200

# 05-08. Raked limestone shelves next to the rift lake.
surface address 0 75292 130012 146 -1.749 0.12
wait frames 35
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
wait until stream.chunks.simulation_tick >= 1200 timeout 3600
assert stream.chunks.simulation_tick <= 1201 && stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0
world time 0.405
photo on
photo fov 102
photo move 0 0 500
wait frames 35
wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
screenshot
repeat 3 {
    photo move 0.75 0 0
    wait frames 5
    assert !camera.inside_solid && camera.photo && camera.fov == 102
    wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
    screenshot
}
photo off
wait frames 12
wait until !camera.returning && stream.surface_ready timeout 7200

# 09-12. Keep the bark and foliage legible at close range.
teleport 310332.5 159 166402.5 0.725232 0.11
wait frames 35
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
wait until stream.chunks.simulation_tick >= 1900 timeout 3600
assert stream.chunks.simulation_tick <= 1901 && stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0
world time 0.405
photo on
photo fov 78
wait frames 18
wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
screenshot
repeat 3 {
    photo move 0.038 0 0
    wait frames 5
    assert !camera.inside_solid && camera.photo && camera.fov == 78
    wait until camera.surface_ready && render.coverage.target_missing_sections == 0 && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
    screenshot
}
exit 0
