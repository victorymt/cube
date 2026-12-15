# Pine Bay. Clear-air skyline, then the same cumulus deck from below, inside and above.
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
surface address 0 1871 1807 142 0.09 -0.38
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 210
screenshot
surface address 0 1871 1807 142 2.85 -0.38
wait frames 165
screenshot
surface address 0 1871 1807 2 2.85 0.36
wait frames 80
screenshot
weather cloud cumulus 0.65 36000
wait frames 200
screenshot
surface address 0 1871 1807 60 2.85 0.06
wait frames 50
screenshot
surface address 0 1871 1807 142 2.85 -0.38
wait frames 50
screenshot
weather cloud clear
weather force heavy-rain 0.9 36000
surface address 0 1871 1807 2 2.85 0.16
wait frames 200
screenshot
exit 0
