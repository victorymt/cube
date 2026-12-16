"""Replay real Homeworld uploads, a dive, a reversal and a low sea crossing."""
from math import dist
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops


def changed(a, b):
    # Exclude HUD and notifications. Count pixels with a large change in any channel.
    with Image.open(a.with_suffix('.png')) as first, Image.open(b.with_suffix('.png')) as second:
        assert first.size == second.size == (1280, 720)
        delta = ImageChops.difference(first.convert('RGB'), second.convert('RGB'))
        r, g, b = delta.crop((0, 155, 1280, 545)).split()
        return sum(ImageChops.lighter(r, ImageChops.lighter(g, b)).histogram()[33:])


def verify(root, flight):
    paths = sorted((root / 'screenshots').glob('*.txt'))
    assert len(paths) == (183 if flight else 4), root
    positions, coverage, distances = [], [], []
    for path in paths:
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        counts = {k.removeprefix('render.coverage.live_'): int(v) for k, v in info.items()
                  if k.startswith('render.coverage.live_')}
        assert counts['requested'] == counts['local'] + counts['backup'] > 0, path
        assert counts['backup'] and not counts['pending'] and not counts['missing'] and not counts['duplicates'], path
        assert int(info['render.coverage.main_water_draws']) > 0, path
        assert info['render.coverage.main_target_lod_missing_sections'] == '0', path
        assert info['environment.underwater'] == 'false', path
        coverage.append(counts)
        distances.append(int(info['render.distance_chunks']))
        positions.append(tuple(map(float, info['camera.position'].split(','))))
    if flight:
        assert positions[0] == positions[1] == positions[2]
        assert [c['held'] for c in coverage[:3]] == [0, 1, 0]
        assert coverage[0]['local'] == coverage[1]['local'] + 1 == coverage[2]['local']
        assert coverage[0]['backup'] == coverage[1]['backup'] - 1 == coverage[2]['backup']
        assert positions[0][1] - positions[62][1] > 20
        assert dist(positions[0], positions[122]) < 2
        assert dist(positions[123], positions[-1]) > 25
        assert len({c['local'] for c in coverage[3:123]}) > 1
        compare = paths[1:3]
    else:
        assert distances == [12, 8, 5, 12] and len(set(positions)) == 1
        assert coverage[0]['local'] > coverage[2]['local']
        compare = paths[1:]
    for path in compare:
        count = changed(paths[0], path)
        assert count < 500, (path, count)
    print('Live LOD replay passed', root)


if __name__ == '__main__':
    for scene in ('live', 'identity'):
        directory = Path(tempfile.mkdtemp(prefix=f'pine-bay-{scene}-'))
        print(directory, flush=True)
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        f'docs/visual/pine-bay-lod-{scene}.dsl', '--run-dir', directory,
                        '--resolution', '1280x720', '--timeout', '360'], check=True)
        verify(directory, scene == 'live')
