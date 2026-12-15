#!/usr/bin/env bash
set -euo pipefail

binary=$(realpath "${1:-build/normal/voxelcraft}")
repo=$(cd "$(dirname "$0")/.." && pwd)
if [[ -z "${WAYLAND_DISPLAY:-}" || -z "${XDG_RUNTIME_DIR:-}" ||
      ! -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]]; then
    echo 'an active Wayland session is required' >&2
    exit 2
fi
runtime=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-cloud-altitude.XXXXXX")
ln -s "$repo/assets" "$runtime/assets"
cp "$repo/tests/scenes/cloud_altitude_replay.dsl" "$runtime/check.dsl"
set +e
(cd "$runtime" && timeout 120 "$binary" --debug-resolution 960x640 \
    --debug-script "$runtime/check.dsl" --debug-trace "$runtime/trace.jsonl") \
    > "$runtime/game.log" 2>&1
status=$?
set -e
printf 'cloud altitude e2e artifacts: %s\n' "$runtime"
if ((status != 0)); then
    tail -50 "$runtime/game.log"
    exit "$status"
fi
rg 'DEBUG_CONTROL capture ok|DEBUG_SCRIPT exit' "$runtime/game.log"
[[ $(rg -c '^DEBUG_CONTROL capture ok ' "$runtime/game.log") == 4 ]]
for report in "$runtime"/screenshots/*.txt; do
    rg -q '^weather.cloud_reference_y=80\.000000$' "$report"
    awk -F= '/^weather.cloud_layer_0_base_height=/ { base = $2 }
             /^weather.cloud_base_height=/ { summary = $2 }
             END { exit !(base > 70 && base < 110 && base == summary) }' "$report"
done

"$repo/scripts/run-scene.sh" --binary "$binary" --no-trace \
    --scene-file "$repo/docs/visual/pine-bay-clouds.dsl" --run-dir "$runtime/bay"
python3 - "$runtime/bay/screenshots" <<'PY'
from pathlib import Path
import sys
from PIL import Image, ImageStat

reports = sorted(Path(sys.argv[1]).glob('*.txt'))
assert len(reports) == 4
bases = []
for i, path in enumerate(reports):
    fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
    assert fields['coverage.cube.local_terrain_ready'] == 'true', path
    assert fields['camera.inside_solid'] == 'false', path
    assert fields['weather.cloud_layer_0_name'] == ('Cumulus' if i < 2 else 'Nimbostratus'), path
    base = float(fields['weather.cloud_reference_y']) + float(fields['weather.cloud_layer_0_base_height'])
    bases.append(base)
    eye = float(fields['camera.position'].split(',')[1])
    assert base - eye > (45 if i < 2 else 35), (path, base, eye)
    if i in (1, 2):
        assert 103 < eye < 104, path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            # The sky beside the spire must stay clear of the cloud bank.
            gap = ImageStat.Stat(image.crop((80, 344, 500, 405)))
            assert gap.mean[2] - gap.mean[0] > (40 if i == 1 else 32), path
            # A blank sky would also leave this gap. Check cloud detail above it.
            overhead = ImageStat.Stat(image.crop((80, 90, 500, 190)))
            if i == 1:
                assert overhead.stddev[0] > 7, path
            else:
                assert overhead.mean[2] < gap.mean[2] - 10, path
assert bases[0] == bases[1] > bases[2] == bases[3], bases
PY
printf '%s\n' 'cloud altitude e2e passed'
