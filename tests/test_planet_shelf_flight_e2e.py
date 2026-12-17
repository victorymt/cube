"""Verify a single ship travels beneath and above the same detached rock."""
from pathlib import Path
import subprocess
import sys
import tempfile
from PIL import Image, ImageStat


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and log.count('surface address ok') == 1
    assert log.count('ship begin ok') == 1 and log.count('ship exit ok') == 1
    assert not any('DEBUG_CONTROL ' + c in log for c in ('teleport', 'load result', 'surface pose'))
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 22, len(reports)
    path, positions = [], []
    for i, file in enumerate(reports):
        s = dict(line.split('=', 1) for line in file.read_text().splitlines() if '=' in line)
        path.append(float(s['ship.travelled']))
        positions.append(tuple(map(float, s['player.position'].split(','))))
        assert s['camera.inside_solid'] == 'false' and s['ship.waits'] == '0', file
        assert int(s['ship.contacts']) == int(i >= 20), file
        assert (s['player.driving'] == 'true') == (0 < i < 21), file
        for k in ('live_missing', 'far_missing', 'live_duplicates'):
            assert int(s['render.coverage.' + k]) == 0, (file, k)
        if i in (0, 19, 20, 21):
            assert int(s['render.coverage.live_local']) > 0, file
        with Image.open(file.with_suffix('.png')) as image:
            assert ImageStat.Stat(image.convert('L')).stddev[0] > 2, file
    x, y, z = positions[0]
    assert y == 2200 and all(p[1] == y for p in positions[:10])
    assert positions[9][2] - z > 2150 and positions[10][1] > 3800
    assert all(abs(p[0] - x) < .5 for p in positions[:21])
    assert all(a[2] < b[2] for a, b in zip(positions[1:8], positions[2:9]))
    assert all(a[2] > b[2] for a, b in zip(positions[10:18], positions[11:19]))
    assert all(abs(p[2] - z) < .5 for p in positions[18:21])
    assert 3520 < positions[19][1] < 3570 and abs(positions[20][1] - 3514) < .02
    assert path == sorted(path) and 6640 < path[-1] < 6850
    print(f'Continuous {path[-1]:.2f} m shelf flight, one landing, no terrain waits')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-shelf-flight-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-shelf-flight.dsl', '--run-dir', directory,
                        '--timeout', '900'], check=True)
        verify(directory)
