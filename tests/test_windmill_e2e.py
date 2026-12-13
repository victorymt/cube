#!/usr/bin/env python3
"""Pine Bay visual landmark acceptance from todo/12-natural-landscapes.md.
Check the actual rendered sails, cast shadow, simulation and streamed anchor.
The C test covers placement and transforms independently of the GPU.
"""
from math import remainder, tau
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def verify(root):
    assert 'GAME_WINDOW mode=hidden ' in (root / 'game.log').read_text()
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 12
    images, ticks, angles, hubs, speeds, shadows = [], [], [], [], [], []
    for i, path in enumerate(reports):
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert int(fields['render.coverage.main_target_lod_missing_sections']) == 0
        assert fields['render.debug_mode'] == ('shadow' if i in (8, 9) else 'final')
        if i == 10:
            assert int(fields['render.windmill.visible']) == 0
        else:
            assert int(fields['render.windmill.visible']) > 0
            assert fields['render.windmill.site'] == '0,1864,1800,108'
        hubs.append(fields['render.windmill.hub'])
        ticks.append(int(fields['capture.simulation_tick']))
        angles.append(float(fields['render.windmill.angle']))
        speeds.append(float(fields['render.windmill.speed']))
        shadows.append(int(fields['render.windmill.shadows']))
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            images.append(image.convert('RGB'))
            assert max(hi-lo for lo, hi in images[-1].getextrema()) > 40
    assert len(set(hubs[2:10]+hubs[11:])) == 1
    assert ticks[2] < ticks[3] == ticks[4] == ticks[5] < ticks[6] < ticks[7]
    assert angles[3] == angles[4] == angles[5]
    assert speeds[6] == speeds[7] == 0 and angles[6] == angles[7]
    assert speeds[2] == speeds[8] == speeds[11] > 0
    for a, b in [(2, 3), (8, 9), (9, 11)]:
        advance = speeds[a]*(ticks[b]-ticks[a])/60
        assert abs(remainder(angles[b]-angles[a]-advance, tau)) < .001
    assert sum(shadows[8:10]) > 0

    def changed(a, b, box):
        delta = ImageChops.difference(images[a].crop(box), images[b].crop(box))
        return sum(delta.convert('L').histogram()[40:])

    # Sky and upper sails. The lower box is the receiving rock below the tower.
    assert changed(2, 3, (500, 105, 760, 275)) > 500
    assert changed(8, 9, (588, 492, 766, 598)) > 100
    print('Windmill replay passed', root)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='pine-bay-windmill-'))
    print(directory, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--binary',
                    sys.argv[1] if len(sys.argv) > 1 else 'build/normal/voxelcraft',
                    '--no-trace', '--scene-file', 'docs/visual/pine-bay-windmill.dsl',
                    '--run-dir', str(directory), '--timeout', '240'], check=True)
    verify(directory)
