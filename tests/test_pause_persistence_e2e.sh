#!/usr/bin/env bash
# Save failures must leave the pause menu usable and preserve unrelated settings.
set -euo pipefail
run=$(mktemp -d)
trap 'rm -rf "$run"' EXIT
mkdir "$run/voxelcraft_save.txt"
cat > "$run/pause.dsl" <<'DSL'
terrain flat
start
wait until game.screen == "playing" timeout 7200
ui key escape
wait until game.paused timeout 600
let tab_x = ui.screen_width / 2 + 95
let middle = ui.screen_width / 2
ui click ${tab_x} 54
let before_click = debug.frame
wait until debug.frame > before_click + 2 timeout 120
ui click ${middle} 197
let after_click = debug.frame
wait until debug.frame > after_click + 3 timeout 120
assert game.paused
ui key minus
let after_setting = debug.frame
wait until debug.frame > after_setting + 2 timeout 120
exit 0
DSL
scripts/run-scene.sh --scene-file "$run/pause.dsl" --resolution 320x240 \
    --run-dir "$run" --force --no-trace
for field in master_volume=0.900 ambient_volume=0.700 music_volume=0.220 \
             music_enabled=1 weather_damage_enabled=1 geology_enabled=1; do
    grep -Fxq "$field" "$run/voxelcraft_settings.cfg"
done
