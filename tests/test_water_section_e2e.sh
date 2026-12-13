#!/usr/bin/env bash
set -euo pipefail

binary=$(realpath "${1:-build/normal/voxelcraft}")
repo=$(cd "$(dirname "$0")/.." && pwd)
runtime=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-water-section.XXXXXX")
ln -s "$repo/assets" "$runtime/assets"
printf 'water section e2e artifacts: %s\n' "$runtime"

set +e
(cd "$runtime" && timeout 120 "$binary" \
    --chunk-workers "${WATER_SECTION_WORKERS:-auto}" \
    --debug-resolution 1546x930 \
    --debug-script "$repo/tests/scenes/water_section_replay.dsl" \
    --debug-trace "$runtime/trace.jsonl") > "$runtime/game.log" 2>&1
status=$?
set -e
if ((status != 0)); then
    tail -50 "$runtime/game.log"
    exit "$status"
fi

# The lower section must stay untouched both before and after the 30 fluid ticks.
[[ $(grep -cE '^DEBUG_CONTROL fluid inspect ok position=226,63,276 volume=255 .* edits=0 ' \
    "$runtime/game.log") == 2 ]]

shopt -s nullglob
reports=("$runtime"/screenshots/*.txt)
[[ ${#reports[@]} == 2 ]]
for report in "${reports[@]}"; do
    # Fully flooded ocean interiors have no water/air faces at eye level.
    for expected in \
        'environment.eyes_submerged=true' \
        'fluid.local_volume=255' \
        'streaming.surface_ready=true' \
        'streaming.water_section_triangle_count=0'; do
        if ! grep -Fxq "$expected" "$report"; then
            printf 'missing %s in %s\n' "$expected" "$report" >&2
            exit 1
        fi
    done
done
grep -E 'DEBUG_CONTROL capture ok|DEBUG_SCRIPT exit' "$runtime/game.log"
printf '%s\n' 'water section e2e passed (descent and save/load)'

# Pin both views to the same headland. An absent depth resolve gives the
# shoal and the channel the same colour, even when the water pass runs.
for scene in side rain; do
    "$repo/scripts/run-scene.sh" --binary "$binary" \
        --scene-file "$repo/docs/visual/pine-bay-$scene.dsl" \
        --run-dir "$runtime/$scene"
done
python3 - "$repo" "$runtime" <<'PY'
from pathlib import Path
import sys

sys.path.insert(0, str(Path(sys.argv[1]) / 'tests'))
from validate_png import decode_png


def water_patches(scene):
    image, = (Path(sys.argv[2]) / scene / 'screenshots').glob('*.png')
    width, height, stride, rows = decode_png(image)
    assert (width, height) == (1280, 720)

    def mean(x0, x1):
        # The shelf at left and the channel below the gap between the stacks.
        return tuple(sum(rows[y][x*stride + c] for x in range(x0, x1)
                         for y in range(525, 585)) / (60 * (x1 - x0))
                     for c in range(3))

    return mean(80, 210), mean(425, 555)


shoal, channel = water_patches('side')
rain_shoal, rain_channel = water_patches('rain')
if not (shoal[1] > channel[1] + 55 and shoal[1] > shoal[0] + 35
        and channel[2] > channel[1] + 20):
    raise SystemExit(f'water depth gradient missing: {shoal=} {channel=}')
if rain_shoal[1] >= shoal[1] - 25 or rain_channel[2] >= channel[2] - 10:
    raise SystemExit(f'storm response missing: {rain_shoal=} {rain_channel=}')
print('Pine Bay depth and rain image checks passed')
PY
