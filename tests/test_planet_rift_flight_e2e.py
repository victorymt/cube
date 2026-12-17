"""Verify the rift flight and compare the walls through and outside a cloud."""
from math import hypot
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat


def region(image, left, top, right, bottom):
    w, h = image.size
    return ImageStat.Stat(image.crop((round(left*w), round(top*h), round(right*w), round(bottom*h))))


def check_view(clear, clay, cloudy):
    # The three captures must use the same settled terrain and camera.
    frames = (clear, clay, cloudy)
    for key in ('camera.position', 'camera.target', 'camera.fov_y_degrees', 'player.position',
                'ship.travelled', 'world.day_time', 'weather.phenomenon'):
        assert len({report[key] for report, _ in frames}) == 1, key
    for name in ('far_draws', 'far_water', 'far_patches', 'main_solid_triangles',
                 'main_water_triangles', 'active_exact', 'active_half', 'active_quarter'):
        assert len({report['render.coverage.' + name] for report, _ in frames}) == 1, name
    for report, _ in frames:
        for name in ('target_missing_sections', 'live_pending', 'far_pending'):
            assert report['render.coverage.' + name] == '0', name
    r, g, b = clay[1].split()
    assert not ImageChops.difference(r, g).getbbox() and not ImageChops.difference(r, b).getbbox()
    # In clay the open sky is brighter than the water between the two dark walls.
    sky = region(r, .45, .01, .55, .12).mean[0]
    lake = region(r, .42, .78, .61, .95).mean[0]
    left = region(r, .10, .32, .35, .53).mean[0]
    right = region(r, .68, .32, .90, .53).mean[0]
    assert sky > lake + 30 and lake > max(left, right) + 15, (sky, lake, left, right)
    red, _, blue = region(clear[1], .42, .78, .61, .95).mean
    assert blue > red + 15, clear[0]['capture.id']


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and 'DEBUG_CONTROL hud visible=0' in log
    assert log.count('surface address ok') == 1 and log.count('ship begin ok') == 1
    assert 'surface address ok face=0 u=75292 v=130012 radial=2145 ' in log
    for command in ('teleport', 'surface pose', 'load result', 'ship exit', 'block set'):
        assert 'DEBUG_CONTROL ' + command not in log, command
    files = sorted((run / 'screenshots').glob('*.txt'))
    assert len(files) == 11, len(files)
    frames = []
    for i, path in enumerate(files):
        s = dict(row.split('=', 1) for row in path.read_text().splitlines() if '=' in row)
        with Image.open(path.with_suffix('.png')) as source:
            image = source.convert('RGB')
        frames.append((s, image))
        assert s['world.seed'] == '1448040515' and s['player.driving'] == 'true', path
        expected_yaw = -1.749 if i < 8 else 1.3926
        assert abs(float(s['player.yaw_radians']) - expected_yaw) < .01, path
        assert s['camera.inside_solid'] == 'false' and s['camera.third_person'] == 'false', path
        assert s['ship.contacts'] == s['ship.waits'] == '0', path
        assert s['render.debug_mode'] == ('clay' if i in (1, 9) else 'final'), path
        for key in ('far_missing', 'live_missing', 'live_duplicates'):
            assert s['render.coverage.' + key] == '0', (path, key)
        for key in ('far_draws', 'far_water'):
            assert int(s['render.coverage.' + key]) > 0, (path, key)
        assert s['weather.phenomenon'] == 'Clear' and float(s['weather.precipitation']) == 0
        if 2 <= i <= 9:
            assert int(s['weather.forced_cloud_frames']) > 0, path
            assert s['weather.cloud_layer_0_name'] == 'Cumulonimbus', path
            assert float(s['weather.cloud_layer_0_coverage']) == 1, path
            base = float(s['weather.cloud_reference_y']) + float(s['weather.cloud_layer_0_base_height'])
            camera_y = float(s['camera.position'].split(',')[1])
            assert base < camera_y < base + float(s['weather.cloud_layer_0_thickness']), path
        else:
            assert s['weather.cloud_layer_count'] == '0', path
    check_view(frames[0], frames[1], frames[2])
    check_view(frames[10], frames[9], frames[8])
    # Compare a rock-only crop on the far left bank. A cloud flag alone does
    # not establish that the bank is obscured in the composited image.
    contrast = [region(frames[i][1].convert('L'), .14, .25, .38, .56).stddev[0] for i in (0, 2)]
    assert contrast[0] > 12 and contrast[1] < .75 * contrast[0], contrast
    reports = [s for s, _ in frames]
    positions = [tuple(map(float, s['player.position'].split(','))) for s in reports]
    path = [float(s['ship.travelled']) for s in reports]
    fuel = [float(s['ship.fuel']) for s in reports]
    assert path[:3] == [0]*3 and path[7:] == [path[-1]]*4 and 2730 <= path[-1] < 2745
    assert len(set(positions[7:])) == 1 and fuel[-1] < fuel[0] and fuel == sorted(fuel, reverse=True)
    x0, y0, z0 = positions[0]
    assert y0 == 2145 and all(y == y0 for _, y, _ in positions)
    for i in range(3, 8):
        x, _, z = positions[i]
        assert x < positions[i-1][0] and z < positions[i-1][2], i
        assert abs((z0 - z) - .18 * (x0 - x)) < 3, i
        # Near the equator the map distance is slightly shorter at sea level.
        assert .97 * path[i] < hypot(x - x0, z - z0) < path[i], i
        if i < 7:
            assert (i - 2)*500 <= path[i] < (i - 2)*500 + 25, i
            assert abs(float(reports[i]['ship.speed']) - 175) < 1, i
    assert float(reports[7]['ship.speed']) == 0
    print(f'Rift flight {path[-1]:.2f} m at {y0:.0f} m. '
          f'Left bank contrast {contrast[0]:.1f} clear and {contrast[1]:.1f} in cloud.')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-rift-flight-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-rift-flight.dsl', '--run-dir', directory,
                        '--timeout', '900'], check=True)
        verify(directory)
