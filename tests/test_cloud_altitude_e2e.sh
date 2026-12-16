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
(cd "$runtime" && timeout 120 "$binary" --debug-hidden --debug-resolution 960x640 \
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
index=0
for report in "$runtime"/screenshots/*.txt; do
    rg -q '^weather.cloud_reference_y=80\.000000$' "$report"
    awk -F= -v index_in_run="$index" '/^weather.cloud_layer_0_base_height=/ { base = $2 }
             /^weather.cloud_layer_0_thickness=/ { thickness = $2 }
             /^weather.cloud_base_height=/ { summary = $2 }
             END {
                 metric = base > 1000 && base < 2200 && thickness == 1300
                 compressed = base > 70 && base < 110 && thickness < 50
                 exit !(base == summary && (index_in_run < 2 ? metric : compressed))
             }' "$report"
    index=$((index+1))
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
    assert base - eye > (1200 if i < 2 else 400), (path, base, eye)
    assert fields['render.coverage.far_missing'] == '0', path
    if i in (1, 2):
        assert 276 < eye < 277, path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            # Check the gap over the coastal scarp, then its lower rock bands.
            gap = ImageStat.Stat(image.crop((510, 173, 780, 240)))
            assert gap.mean[2] - gap.mean[0] > 30, path
            rock = ImageStat.Stat(image.crop((103, 418, 1038, 544)))
            if i == 1:
                assert rock.stddev[0] > 15 and rock.mean[0] > rock.mean[2], path
            else:
                assert rock.stddev[0] < 14 and rock.mean[2] > rock.mean[0] + 15, path
assert bases[0] == bases[1] > bases[2] == bases[3], bases
PY
printf '%s\n' 'cloud altitude e2e passed'
