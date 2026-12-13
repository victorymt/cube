#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=$(mktemp -d "${TMPDIR:-/tmp}/home-nature.XXXXXXXX")
echo "Homeworld captures in $root"
scripts/run-scene.sh --binary "${1:-build/normal/voxelcraft}" --scene-file docs/visual/pine-bay-tide.dsl --run-dir "$root/tide" --timeout 220
grep -q '^GAME_WINDOW mode=hidden ' "$root/tide/game.log"
grep -q '^HOME_NATURE models=48 ' "$root/tide/game.log"
python3 - "$root/tide/screenshots" <<'PY'
from pathlib import Path
import sys
from PIL import Image

files = sorted(Path(sys.argv[1]).glob('*.txt'))
assert len(files) == 6
for i, f in enumerate(files):
    report = dict(line.split('=', 1) for line in f.read_text().splitlines() if '=' in line)
    assert report['environment.underwater'] == ('true' if i in (2, 3) else 'false'), f
    assert report["weather.name"] == ("Clear" if i < 4 else "Heavy rain")
    assert int(report['render.coverage.main_solid_triangles']) > 0
    assert int(report['render.coverage.main_target_lod_missing_sections']) == 0
    if i in (1, 5):
        assert int(report['environment.water_column_depth']) == 1
    with Image.open(f.with_suffix('.png')) as image:
        assert image.size == (1280, 720)
        assert all(hi - lo > 40 for lo, hi in image.convert('RGB').getextrema())
PY

scripts/run-scene.sh --binary "${1:-build/normal/voxelcraft}" --scene-file docs/visual/pine-bay-current.dsl --run-dir "$root/current" --timeout 220
python3 - "$root/current/screenshots" <<'PY'
from pathlib import Path
from PIL import Image, ImageChops
import sys

# This crop excludes the pause menu, heads-up display and crosshair.
files = sorted(Path(sys.argv[1]).glob('*.txt'))
assert len(files) == 9
frames, ticks, winds = [], [], []
for f in files:
    report = dict(line.split('=', 1) for line in f.read_text().splitlines() if '=' in line)
    assert report['environment.underwater'] == 'true'
    ticks.append(int(report['capture.simulation_tick']))
    winds.append(float(report['weather.wind_drift']))
    with Image.open(f.with_suffix('.png')) as image:
        frames.append(image.convert('RGB').crop((930, 95, 1200, 380)))
assert ticks[0] < ticks[1] < ticks[2] == ticks[3] == ticks[4] < ticks[5]
assert winds[6] > winds[0]
assert frames[3].tobytes() == frames[4].tobytes()
for a,b in [(0,1), (1,2), (5,6), (7,8)]:
    delta = ImageChops.difference(frames[a], frames[b]).convert('L')
    assert sum(delta.histogram()[10:]) > 20, (a, b)
PY
