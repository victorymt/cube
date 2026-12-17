#!/bin/sh
# The DSL checks each transition. Screenshot reports verify that both rendered
# cameras still point exactly where the player aimed throughout those effects.
set -eu
repo=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
binary=${1:-"$repo/build/normal/voxelcraft"}
run_dir=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-camera.XXXXXX")
cd "$repo"
scripts/run-scene.sh --binary "$binary" --run-dir "$run_dir" --no-trace camera_motion
python3 - "$run_dir" <<'PY'
import math
from pathlib import Path
import sys

reports = sorted((Path(sys.argv[1]) / 'screenshots').glob('*.txt'))
if len(reports) != 2:
    raise SystemExit('expected first- and third-person camera reports')
for path, third in zip(reports, ['false', 'true']):
    fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
    if fields['camera.third_person'] != third or fields['camera.inside_solid'] != 'false':
        raise SystemExit(f'unexpected camera mode or obstruction in {path}')
    eye = [float(x) for x in fields['camera.position'].split(',')]
    target = [float(x) for x in fields['camera.target'].split(',')]
    length = math.dist(eye, target)
    direction = [(b - a) / length for a, b in zip(eye, target)]
    yaw = float(fields['player.yaw_radians'])
    pitch = float(fields['player.pitch_radians'])
    expected = [math.sin(yaw) * math.cos(pitch), math.sin(pitch),
                math.cos(yaw) * math.cos(pitch)]
    if not math.dist(direction, expected) < 0.00001:
        raise SystemExit(f'camera drifted from manual aim in {path}')
print(f'camera replay and manual aim checks passed in {sys.argv[1]}')
PY
