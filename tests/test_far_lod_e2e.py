"""Replay fixed face selection, a distant edit and disposable sample storage."""
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops


def captures(directory):
    rows = []
    for path in sorted((directory / 'screenshots').glob('*.txt')):
        report = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        coverage = {k.removeprefix('render.coverage.'): int(v) for k, v in report.items()
                    if k.startswith(('render.coverage.live_', 'render.coverage.far_'))}
        assert coverage['far_pending'] == coverage['live_pending'] == 0, path
        assert coverage['far_missing'] == 0 and coverage['far_patches'] > 0, path
        assert report['camera.inside_solid'] == 'false', path
        assert coverage['far_draws'] + coverage['far_water'] > 0, path
        assert coverage['live_requested'] == coverage['live_local'] + coverage['live_backup'] > 0, path
        assert coverage['live_missing'] == coverage['live_duplicates'] == 0, path
        with Image.open(path.with_suffix('.png')) as image:
            rows.append((coverage, report, image.convert('RGB')))
    return rows


def verify(rows):
    assert len(rows) == 6
    normal, small, large, before, after, corner = rows
    assert all(row[0]['far_draws'] > 0 for row in (normal, small, large, corner))
    assert small[0]['far_patches'] < normal[0]['far_patches'] < large[0]['far_patches']
    assert large[0]['far_faces'] == 63 and corner[0]['far_faces'].bit_count() >= 3
    assert len({r[1]['render.distance_chunks'] for r in rows[:3]}) == 1
    assert before[1]['camera.position'] == after[1]['camera.position']
    assert before[1]['camera.target'] == after[1]['camera.target']
    assert before[0]['far_edited'] == after[0]['far_edited'] > 0

    # Only the distant water surface and exact edited columns are required
    # here. The seabed can be outside the frustum on both visits.
    for coverage, report, _ in (before, after):
        assert coverage['far_water'] > 0
        assert int(report['render.coverage.main_solid_triangles']) > 0

    def bridge(row):
        # The deck crosses the reticle. Require red fragments on both sides.
        image = row[2].crop((590, 340, 690, 380))
        return {(x, y) for y in range(image.height) for x in range(image.width)
                for r, g, b in [image.getpixel((x, y))] if r > g+35 and r > b+20}

    deck = bridge(before)
    assert len(deck) > 24 and min(deck)[0] < 40 and max(deck)[0] > 60
    assert deck == bridge(after)


def replay(root):
    scene = Path('docs/visual/pine-bay-lod-far.dsl').read_text()
    short = scene.split('render far 32')[0] + 'exit 0\n'

    def run(name, script):
        source = root / f'{name}.dsl'
        source.write_text(script)
        subprocess.run(['scripts/run-scene.sh', '--scene-file', source, '--no-trace',
                        '--resolution', '1280x720', '--timeout', '360', '--run-dir', root / name],
                       env=dict(os.environ, XDG_CACHE_HOME=str(root)), check=True)
        return captures(root / name)

    cold = run('cold', scene)
    verify(cold)
    assert cold[0][0]['far_cached'] == 0
    warm, = run('warm', short)
    assert warm[0]['far_cached'] > 0
    other, = run('other', short.replace('1448040515', '1448040516'))
    assert other[0]['far_cached'] == 0
    cache = root / 'voxelcraft-far.bin'
    cache.write_bytes(b'broken')
    rebuilt, = run('rebuilt', short)
    assert rebuilt[0]['far_cached'] == 0 and cache.stat().st_size > 1000
    for row in (warm, rebuilt):
        assert row[0]['far_patches'] == cold[0][0]['far_patches']
        diff = ImageChops.difference(row[2], cold[0][2]).crop((0, 280, 1200, 580))
        assert sum(diff.convert('L').histogram()[24:]) < 500
    print('Far terrain, edit and cache replay passed', root)


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='pine-bay-far-'))
    print(root, flush=True)
    replay(root)
