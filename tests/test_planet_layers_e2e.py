"""Verify a vertical lake crossing and a separate high shelf landing from live reports."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat


def captures(directory, count):
    log = (directory / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log, log[-900:]
    assert log.count('surface address ok') == 1 and 'teleport ok' not in log
    files = sorted((directory / 'screenshots').glob('*.txt'))
    assert len(files) == count, (directory, len(files))
    out = []
    for file in files:
        data = dict(line.split('=', 1) for line in file.read_text().splitlines() if '=' in line)
        assert data['camera.inside_solid'] == 'false' and data['ship.waits'] == '0', file
        for field in ('live_missing', 'far_missing', 'live_duplicates'):
            assert data['render.coverage.' + field] == '0', (file, field)
        with Image.open(file.with_suffix('.png')) as im:
            assert ImageStat.Stat(im.convert('L')).stddev[0] > 2, file
        out.append(data)
    return out


def position(data):
    return tuple(map(float, data['player.position'].split(',')))


def check_sinkhole(directory):
    shots = captures(directory, 10)
    heights = [position(s)[1] for s in shots]
    assert all(a < b for a, b in zip(heights[1:8], heights[2:9])), heights
    assert heights[0] < -160 and heights[8] > 170 and abs(heights[-1] - heights[0]) < 6, heights
    assert all(s['ship.contacts'] == '0' for s in shots)
    assert all(s['player.driving'] == 'true' for s in shots[1:])
    assert all(float(s['ship.speed']) == 0 for s in shots[8:])
    path = 2 * heights[8] - heights[0] - heights[-1]
    assert abs(float(shots[-1]['ship.travelled']) - path) < .1, path
    print(f'Lake to upper gallery and back, {path:.2f} m, zero contacts and waits')


def check_shelf(directory):
    shots = captures(directory, 8)
    landing, exit_ship, walked, restored, reboarded, climbed = shots[2:]
    assert landing['ship.contacts'] == '1' and abs(position(landing)[1] - 3514) < .02
    assert all(s['player.on_ground'] == 'true' and s['player.driving'] == 'false'
               for s in (exit_ship, walked, restored))
    assert position(exit_ship)[2] - position(walked)[2] > 1.5
    assert all(abs(a - b) < .05 for a, b in zip(position(walked), position(restored)))
    assert reboarded['player.driving'] == climbed['player.driving'] == 'true'
    assert position(climbed)[1] > position(landing)[1] + 35
    for shot in (exit_ship, walked):
        assert int(shot['render.coverage.live_local']) > 0, 'surface lost on disembark'
    for shot in (shots[0], restored):
        assert int(shot['render.coverage.live_local']) > 0
        assert shot['render.coverage.target_missing_sections'] == '0'
    print('Landed on detached rock, walked, reloaded edit, reboarded and climbed')


if __name__ == '__main__':
    if len(sys.argv) not in (1, 3):
        sys.exit('usage: test_planet_layers_e2e.py [SINKHOLE_RUN SHELF_RUN]')
    for i, (name, verify) in enumerate((('sinkhole', check_sinkhole), ('shelf', check_shelf))):
        if len(sys.argv) == 3:
            run = Path(sys.argv[i + 1])
        else:
            run = Path(tempfile.mkdtemp(prefix=f'planet-{name}-'))
            subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                            f'docs/visual/planet-{name}.dsl', '--run-dir', run,
                            '--timeout', '900'], check=True)
        verify(run)
