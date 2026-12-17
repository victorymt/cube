"""Check Homeworld launch, orbit hand-off and a powered return to the pier."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat


def verify_clouds(reports, frames):
    # These are readings at the ship. In vacuum the pilot should still see
    # the cloud deck on the home planet without acquiring local weather.
    for i, report in enumerate(reports):
        if report['world.dimension'] == 'space':
            assert report['weather.cloud_layer_count'] == '0', i
        else:
            assert report['weather.cloud_layer_0_name'] == 'Cumulus', i
            assert abs(float(report['weather.cloud_layer_0_coverage']) - .7) < .001, i
    # The eastern ocean in this view is very dark in clear weather. Check
    # cloud coverage there and agreement of the moving clouds across the disc.
    for i in (1, 5, 6, 7):
        sea = frames[i].crop((696, 360, 728, 447)).convert('L')
        assert ImageStat.Stat(sea).mean[0] > 88, (i, 'clouds disappeared over the sea')
    disc = (562, 330, 718, 486)
    a, b = [frames[i].crop(disc).reduce(6) for i in (5, 6)]
    change = ImageStat.Stat(ImageChops.difference(a, b)).mean
    assert max(change) < 8, ('cloud pattern changed at the handoff', change)
    print('Cloud transition mean RGB change', [round(value, 2) for value in change])


def verify(run, cloud=False):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert log.count('DEBUG_CONTROL ui key scheduled key=e') == (1 if cloud else 3)
    assert log.count('DEBUG_CONTROL teleport ') == 1
    assert log.count('DEBUG_CONTROL ship begin ') == 1
    reports = []
    frames = []
    for path in sorted((run / 'screenshots').glob('*.txt')):
        assert path.with_suffix('.png').is_file(), path
        report = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert report['camera.inside_solid'] == 'false', path
        assert report['ship.contacts'] == report['ship.waits'] == '0', path
        if report['world.dimension'] == 'home':
            for field in ('far_missing', 'live_missing', 'live_duplicates', 'monument_missing'):
                assert report['render.coverage.' + field] == '0', (field, path)
            assert float(report['ship.speed']) <= 3200.01, path
        if len(reports) < 8:
            with Image.open(path.with_suffix('.png')) as image:
                assert image.size == (1280, 720), path
                frames.append(image.convert('RGB'))
        reports.append(report)
    expected = ['home'] * 2 + (['space'] * 4 + ['home'] * 2 if cloud else ['space'] * 3 + ['home'] * 10)
    assert [r['world.dimension'] for r in reports] == expected, (run, len(reports))
    positions = [tuple(map(float, r['player.position'].split(','))) for r in reports]
    height = [y for x, y, z in positions]
    assert 398000 < height[1] < 400000
    returned = 6 if cloud else 5
    assert all(y == 396000 for y in height[returned:8])
    assert len({(x, z) for x, y, z in positions[:2] + positions[returned:]}) == 1
    # Both sides of the transition must draw the same complete cut.
    # A sphere or a partially populated first frame fails even if subsequent
    # frames recover before the pilot starts descending.
    assert len({r['render.coverage.far_patches'] for r in reports[:8]}) == 1
    for i in range(8):
        assert reports[i]['render.coverage.far_faces'] == '63'
        assert int(reports[i]['render.coverage.far_draws']) > 0
        assert int(reports[i]['render.coverage.far_water']) > 0
        assert int(reports[i]['render.coverage.monument_parts']) > 0
        for field in ('far_pending', 'far_missing', 'far_built'):
            assert reports[i]['render.coverage.' + field] == '0', (field, i)
        assert reports[i]['coverage.cube.admitted'] == '0'
    for i in (1, 2, *range(returned - 1, 8)):
        assert abs(float(reports[i]['player.yaw_radians'])) < .001, i
        assert abs(float(reports[i]['player.pitch_radians']) + 1.45) < .001, i
    # The approach animates while world simulation is paused. The launch
    # cruise lens must settle before the return switches coordinate frames.
    fov = [float(r['camera.fov_y_degrees']) for r in reports[:8]]
    assert fov[1] > fov[0] + 10, ('missing launch cruise lens', fov)
    assert reports[returned - 1]['ui.landing_transition_active'] == 'true'
    for i in (returned - 1, returned):
        assert abs(fov[i] - fov[0]) < .1, ('unsettled approach lens', i, fov)
    if cloud:
        verify_clouds(reports, frames)
        return
    # The first space frame is already receding. Test geography at the end
    # of alignment, where FOV and orbital radius have converged. Compare the
    # same ice cap and ocean, avoiding the HUD and the crosshair.
    ice = (614, 329, 660, 353)
    sea = (665, 387, 686, 421)
    for i in (1, 2, 4, 5, 7):
        cap = ImageStat.Stat(frames[i].crop(ice)).mean
        ocean = ImageStat.Stat(frames[i].crop(sea)).mean
        assert cap[0] > ocean[0] + 55 and cap[2] > 130, (i, cap, ocean)
        assert ocean[2] > ocean[0] + 22, (i, ocean)
    region = (575, 344, 694, 459)
    change = ImageChops.difference(frames[4].crop(region), frames[5].crop(region))
    assert max(ImageStat.Stat(change).mean) < 8, 'orbit changed at the handoff'
    for i in (5, 6, 7, 14):
        assert float(reports[i]['ship.speed']) == 0
        assert all(v == 0 for v in map(float, reports[i]['player.velocity'].split(',')))
    distance = [float(r['ship.travelled']) for r in reports]
    fuel = [float(r['ship.fuel']) for r in reports]
    assert distance[2] == distance[6] < distance[7]
    assert fuel[2] == fuel[6] > fuel[7]
    for i in range(8, len(reports)):
        assert height[i] < height[i - 1] and fuel[i] < fuel[i - 1]
        assert abs(distance[i] - distance[7] - (height[7] - height[i])) < 2, i
    assert int(reports[-1]['coverage.cube.ready']) > 0
    assert int(reports[-1]['render.coverage.monument_parts']) > 0
    print(f'Two transfers, powered descent {height[7] - height[-1]:.1f} m, '
          f'returned at {height[-1]:.1f} m with {fuel[-1]:.2f} fuel', run)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, nargs='?')
    parser.add_argument('--cloud', action='store_true', help='check the shorter cumulus round trip')
    args = parser.parse_args()
    if args.run is None:
        args.run = Path(tempfile.mkdtemp(prefix='planet-transfer-'))
        scene = 'planet-transfer-cloud' if args.cloud else 'planet-transfer'
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        f'docs/visual/{scene}.dsl', '--run-dir', args.run,
                        '--timeout', '900'], check=True)
    verify(args.run, args.cloud)
