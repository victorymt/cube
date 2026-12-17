# Fixed eye and distance. Compare remote detail and resident buffers.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 5
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1871 1807 142 2.85 -0.38
wait until stream.surface_ready && stream.cube.available timeout 7200
wait frames 90

render far 160 1
wait frames 10
wait until render.coverage.far_quality == 1 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 8
assert render.coverage.far_range == 160 && render.coverage.far_missing == 0
assert render.coverage.far_upload_limit == 64 && render.coverage.far_upload_budget_us == 2000
assert render.coverage.far_resident >= render.coverage.far_patches && render.coverage.far_tickets == 0
assert render.coverage.far_gpu_vertex_bytes > 0 && render.coverage.far_cpu_tile_bytes > 0
assert render.coverage.far_upload_bytes == 0 && render.coverage.far_cached <= render.coverage.far_resident
let tiles1 = render.coverage.far_resident
screenshot

render far 160 2
wait frames 10
wait until render.coverage.far_quality == 2 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 8
assert render.coverage.far_range == 160 && render.coverage.far_missing == 0
assert render.coverage.far_upload_limit == 96 && render.coverage.far_upload_budget_us == 3000
assert render.coverage.far_resident >= render.coverage.far_patches && render.coverage.far_tickets == 0
assert render.coverage.far_gpu_vertex_bytes > 0 && render.coverage.far_cpu_tile_bytes > 0
assert render.coverage.far_upload_bytes == 0 && render.coverage.far_cached <= render.coverage.far_resident
assert render.coverage.far_resident > tiles1
let tiles2 = render.coverage.far_resident
screenshot

render far 160 3
wait frames 10
wait until render.coverage.far_quality == 3 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 8
assert render.coverage.far_range == 160 && render.coverage.far_missing == 0
assert render.coverage.far_upload_limit == 128 && render.coverage.far_upload_budget_us == 4000
assert render.coverage.far_resident >= render.coverage.far_patches && render.coverage.far_tickets == 0
assert render.coverage.far_gpu_vertex_bytes > 0 && render.coverage.far_cpu_tile_bytes > 0
assert render.coverage.far_upload_bytes == 0 && render.coverage.far_cached <= render.coverage.far_resident
assert render.coverage.far_resident > tiles2
screenshot
exit 0
