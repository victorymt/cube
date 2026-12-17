"""Check Homeworld launch, orbit hand-off and a powered return to the pier."""
from pathlib import Path
import subprocess
import sys
import tempfile


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert log.count('DEBUG_CONTROL ui key scheduled key=e') == 3
    assert log.count('DEBUG_CONTROL teleport ') == 1
    assert log.count('DEBUG_CONTROL ship begin ') == 1
    reports = []
    for path in sorted((run / 'screenshots').glob('*.txt')):
        assert path.with_suffix('.png').is_file(), path
        report = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert report['camera.inside_solid'] == 'false', path
        assert report['ship.contacts'] == report['ship.waits'] == '0', path
        if report['world.dimension'] == 'home':
            for field in ('far_missing', 'live_missing', 'live_duplicates', 'monument_missing'):
                assert report['render.coverage.' + field] == '0', (field, path)
            assert float(report['ship.speed']) <= 3200.01, path
        reports.append(report)
    assert len(reports) == 14, (run, len(reports))
    assert [r['world.dimension'] for r in reports] == ['home'] * 2 + ['space'] * 2 + ['home'] * 10
    positions = [tuple(map(float, r['player.position'].split(','))) for r in reports]
    height = [y for x, y, z in positions]
    assert 398000 < height[1] < 400000
    assert height[4:7] == [396000] * 3
    assert len({(x, z) for x, y, z in positions[:2] + positions[4:]}) == 1
    for i in (0, 1, 5, 6):
        assert reports[i]['render.coverage.far_faces'] == '63'
        assert int(reports[i]['render.coverage.far_draws']) > 0
        assert reports[i]['coverage.cube.admitted'] == '0'
    for i in (4, 5, 6, 13):
        assert float(reports[i]['ship.speed']) == 0
        assert all(v == 0 for v in map(float, reports[i]['player.velocity'].split(',')))
    distance = [float(r['ship.travelled']) for r in reports]
    fuel = [float(r['ship.fuel']) for r in reports]
    assert distance[2] == distance[5] < distance[6]
    assert fuel[2] == fuel[5] > fuel[6]
    for i in range(7, len(reports)):
        assert height[i] < height[i - 1] and fuel[i] < fuel[i - 1]
        assert abs(distance[i] - distance[6] - (height[6] - height[i])) < 2, i
    assert int(reports[-1]['coverage.cube.ready']) > 0
    assert int(reports[-1]['render.coverage.monument_parts']) > 0
    print(f'Two transfers, powered descent {height[6] - height[-1]:.1f} m, '
          f'returned at {height[-1]:.1f} m with {fuel[-1]:.2f} fuel', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-transfer-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-transfer.dsl', '--run-dir', directory,
                        '--timeout', '900'], check=True)
        verify(directory)
