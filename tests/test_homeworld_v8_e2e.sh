#!/usr/bin/env bash
# Independent Homeworld spawns and fresh-process save recovery in private directories.
set -euo pipefail
cd "$(dirname "$0")/.."
binary=$(realpath "${1:-build/normal/voxelcraft}")
root=$(mktemp -d "${TMPDIR:-/tmp}/homeworld-v8.XXXXXXXX")
echo "Homeworld captures in $root"
run_scene() {
    scripts/run-scene.sh --binary "$binary" --scene-file "$1" --run-dir "$root/$2" --timeout 240
    grep -q '^GAME_WINDOW mode=hidden ' "$root/$2/game.log"
    grep -q '^HOME_NATURE models=48 ' "$root/$2/game.log"
}
for seed in 1448040515 1234 3; do
    cat >"$root/spawn.dsl" <<DSL
terrain varied
world seed $seed
start
wait until game.screen == "playing" timeout 7200
view first
hud debug off
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
assert world.surface_topology == "cube-grid"
screenshot
exit 0
DSL
    run_scene "$root/spawn.dsl" "spawn-$seed"
    grep -qx "world.seed=$seed" "$root/spawn-$seed"/screenshots/*.txt
done
for scene in pine-bay-motion pine-bay-revisit homeworld-edges; do
    run_scene "docs/visual/$scene.dsl" "$scene"
done
mkdir "$root/reload"
ln -s "$PWD/assets" "$root/reload/assets"
for phase in save load; do
    script=$root/reload/$phase.dsl
    sed '/^exit 0$/d' "tests/scenes/v30_cube_reload_$phase.dsl" > "$script"
    # Revisit the same forest after the edit in both independent processes.
    sed -n '/^hud debug off$/,/^screenshot$/p' docs/visual/pine-bay-revisit.dsl >> "$script"
    echo 'exit 0' >> "$script"
    (cd "$root/reload" && timeout --kill-after=5s 240s "$binary" --debug-hidden \
        --debug-resolution=1280x720 --debug-script "$script" > "$phase.log" 2>&1)
    mv "$root/reload/screenshots" "$root/reload/$phase-captures"
    grep -q '^GAME_WINDOW mode=hidden ' "$root/reload/$phase.log"
    grep -q '^HOME_NATURE models=48 ' "$root/reload/$phase.log"
done
grep -Fqx 'DEBUG_CONTROL save result=Saved map to voxelcraft_save.txt (1 edits).' "$root/reload/save.log"
grep -Fqx 'DEBUG_CONTROL load result=Loaded voxelcraft_save.txt (1 edits).' "$root/reload/load.log"
python3 - "$root" <<'PY'
from pathlib import Path
from PIL import Image
import sys
root = Path(sys.argv[1])
def read_capture(file):
    report = dict(line.split('=', 1) for line in file.read_text().splitlines() if '=' in line)
    assert report['coverage.cube.local_terrain_ready'] == 'true', file
    assert int(report['render.coverage.main_solid_triangles']) > 0, file
    with Image.open(file.with_suffix('.png')) as image:
        assert image.size == (1280, 720) and all(hi > lo for lo, hi in image.convert('RGB').getextrema())
    return report

for name, count in [('spawn-3', 1), ('spawn-1234', 1), ('spawn-1448040515', 1),
                    ('pine-bay-motion', 12), ('pine-bay-revisit', 2), ('homeworld-edges', 15)]:
    files = sorted((root / name / 'screenshots').glob('*.txt'))
    assert len(files) == count, name
    for file in files:
        report = read_capture(file)
        if name.startswith('spawn-'):
            assert report['player.on_ground'] == 'true', file
            assert report['environment.underwater'] == 'false', file

captures = []
for phase in ('save', 'load'):
    file, = (root / 'reload' / (phase + '-captures')).glob('*.txt')
    report = read_capture(file)
    assert report['render.coverage.main_target_lod_missing_sections'] == '0'
    captures.append(report)
for key in ('world.seed', 'camera.position', 'render.distance_chunks', 'render.coverage.main_drawn_sections',
            'render.coverage.main_solid_triangles', 'render.coverage.main_water_triangles',
            'render.coverage.main_flora_triangles'):
    assert captures[0][key] == captures[1][key], (key, captures[0][key], captures[1][key])
PY
