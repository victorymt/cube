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
