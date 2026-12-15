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
for scene in side rain ridge revisit; do
    "$repo/scripts/run-scene.sh" --binary "$binary" \
        --scene-file "$repo/docs/visual/pine-bay-$scene.dsl" \
        --run-dir "$runtime/$scene"
done
python3 - "$repo" "$runtime" <<'PY'
from pathlib import Path
import sys

sys.path.insert(0, str(Path(sys.argv[1]) / 'tests'))
from validate_png import decode_png


def image_patch(scene):
    image, = (Path(sys.argv[2]) / scene / 'screenshots').glob('*.png')
    width, height, stride, rows = decode_png(image)
    assert (width, height) == (1280, 720)

    def mean(x0, x1, y0=525, y1=585):
        return tuple(sum(rows[y][x*stride + c] for x in range(x0, x1)
                         for y in range(y0, y1)) / ((y1 - y0) * (x1 - x0))
                     for c in range(3))
    return mean


clear = image_patch('side')
rain = image_patch('rain')
shoal, channel = clear(80, 210), clear(425, 555)
rain_shoal, rain_channel = rain(80, 210), rain(425, 555)
if not (shoal[1] > channel[1] + 55 and shoal[1] > shoal[0] + 35
        and channel[2] > channel[1] + 20):
    raise SystemExit(f'water depth gradient missing: {shoal=} {channel=}')
if rain_shoal[1] >= shoal[1] - 25 or rain_channel[2] >= channel[2] - 10:
    raise SystemExit(f'storm response missing: {rain_shoal=} {rain_channel=}')
print('Pine Bay depth and rain image checks passed')

# The right headland used to have sky showing through it. Check the blue
# channel against open sky, and the distant sea against the channel below.
sky = clear(170, 250, 278, 296)
headland = clear(1195, 1218, 291, 317)
sea = clear(70, 210, 337, 375)
if not (sky[2] - headland[2] > 20 and channel[2] + 30 < sea[2] < sky[2] - 15):
    raise SystemExit(f'coastal horizon missing: {sky=} {headland=} {sea=} {channel=}')
ridge = image_patch('ridge')
# The old central crest patch was mostly treetops. Use the exposed
# mountain and open sky to the left of the first tall tree instead.
behind = ridge(0, 45, 271, 298)
crest = ridge(0, 45, 313, 328)
slope = ridge(0, 140, 358, 410)
if not (behind[2] - crest[2] > 30 and crest[2] - slope[2] > 30 and slope[1] > slope[0] + 15):
    raise SystemExit(f'inland relief missing: {behind=} {crest=} {slope=}')
# The coarse tree line used to become bare spikes or flat, low canopies.
canopy = ridge(68, 128, 304, 344)
if not (canopy[2] < behind[2] - 35 and canopy[1] > canopy[0] + 20):
    raise SystemExit(f'inland canopy missing: {behind=} {canopy=}')
print('Pine Bay horizon, ridge and canopy checks passed')
PY
