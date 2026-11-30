#!/usr/bin/env bash
set -eu
# Three fresh Hyprland processes per site. Keep the same binary for all runs.
cd "$(dirname "$0")/.."
root=${1:-$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-cube-profile.XXXXXX")}
binary=${2:-build/normal/voxelcraft}
for spec in 'seam 1234 0 3 1032 12 10' 'corner 3 0 19 0 12 13' 'pole 36 2 2048 2048 12 10' 'center 5 4 2048 2048 12 11' 'distance4 5 4 2048 2048 2 11' 'distance8 5 4 2048 2048 6 11' 'empty 20 4 2048 2048 12 10'; do
    read -r label seed face u v distance y <<<"$spec"
    # The center camera adds two chunks for altitude; profile actual distances 4 and 8.
    dest="$root/$label"
    mkdir -p "$dest"
    wall_u=$((u+3))
    [[ $label != seam ]] || wall_u=3
    cat >"$dest/scene.dsl" <<DSL
terrain varied
world seed $seed
start
wait until game.screen == "playing" timeout 7200
fly on
view first
hud debug off
world time 0.5
weather force clear 0.0 36000
weather damage off
view distance $distance
surface address $face $u $v 4 0 -1.1
stream profile
DSL
    if [[ $label != empty ]]; then
        cat >>"$dest/scene.dsl" <<DSL
cell inspect address $face $wall_u $v $y
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
DSL
    fi
    if [[ $label == seam ]]; then
        cat >>"$dest/scene.dsl" <<DSL
cell inspect address 4 4093 1032 10
wait until cell.known timeout 1800
assert cell.block == "Stone Bricks"
DSL
    fi
    cat >>"$dest/scene.dsl" <<'DSL'
wait until perf.report_written timeout 1800
assert stream.cube.local_terrain_ready
assert render.coverage.main_drawn_sections > 0
screenshot
exit 0
DSL
    for repeat in 1 2 3; do
        scripts/run-scene.sh --binary "$binary" --no-trace --timeout 240 --scene-file "$dest/scene.dsl" --run-dir "$dest/run$repeat"
    done
done
