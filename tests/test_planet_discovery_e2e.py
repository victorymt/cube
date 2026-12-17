"""Check the forest survey, radio pin, automatic return and vertical landing."""
from math import asin, cos, sin, sqrt, tau
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image


# Homeworld reports longitude and latitude as equatorial arc lengths in metres.
RADIUS = 1_048_576 / tau


def distance(a, b):
    x, z = a[0], a[-1]
    u, v = b[0], b[-1]
    h = sin((z - v) / (2 * RADIUS)) ** 2
    h += cos(z / RADIUS) * cos(v / RADIUS) * sin((x - u) / (2 * RADIUS)) ** 2
    return 2 * RADIUS * asin(sqrt(h))


def read_pins(log):
    selections = re.findall(r'marker list ok dimension=home surface=0 count=2 target=(\d+)', log)
    pins = re.findall(r'marker item id=(\d+) x=([\d.-]+) z=([\d.-]+) color=(\w+) '
                      r'target=(\d) name=([^\n]+)', log)
    assert len(pins) == 4 and len(selections) == 2, (selections, pins)
    home, site, back, same_site = pins
    assert selections == [site[0], home[0]] and site[0] != home[0]
    assert home[3:5] == ('green', '0') and site[3:5] == ('cyan', '1')
    assert re.fullmatch(r'ring [0-9A-F]{8}', site[-1]), site
    for a, b in ((home, back), (site, same_site)):
        assert a[:4] == b[:4] and a[5] == b[5] and a[4] != b[4], (a, b)
    return tuple(map(float, home[1:3])), tuple(map(float, site[1:3]))


def check_instruments(frames):
    def count(frame, box, color):
        with Image.open(frames[frame - 1]) as image:
            assert image.size == (1280, 720), image.size
            region = image.crop(box).convert('RGB')
            palette = region.getcolors(region.width * region.height)
            return sum(n for n, rgb in palette if max(abs(x-y) for x, y in zip(rgb, color)) <= 8)

    # The amber diamond starts above the reticle. It turns cyan inside it.
    assert count(4, (618, 215, 662, 270), (255, 201, 114)) >= 20
    assert count(5, (618, 335, 662, 385), (85, 247, 213)) >= 20
    # The newest observation occupies the first row. The mint selection
    # stripe must move down to the clearing for the return leg.
    for frame, index in ((2, 0), (6, 0), (13, 1)):
        for row in (0, 1):
            y = 255 + row * 38
            stripe = count(frame, (398, y, 401, y + 35), (119, 225, 189))
            assert (stripe >= 80) == (row == index), (frame, row, stripe)


def read_reports(directory):
    reports = []
    images = directory / 'screenshots'
    for path in images.glob('*.txt'):
        assert path.with_suffix('.png').is_file(), path
        s = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert s['world.dimension'] == 'home' and s['camera.inside_solid'] == 'false', path
        assert s['ship.waits'] == '0', path
        for key in ('live_missing', 'live_duplicates', 'far_missing', 'monument_missing'):
            assert s['render.coverage.' + key] == '0', (path, key)
        live = [int(s['render.coverage.live_' + key]) for key in ('local', 'backup', 'pending')]
        assert sum(live) == int(s['render.coverage.live_requested']), path
        s['image'] = path.with_suffix('.png')
        reports.append(s)
    assert len(reports) == 21 == len(list(images.glob('*.png'))), (directory, len(reports))
    reports.sort(key=lambda s: int(s['render.coverage.frame_sequence']))
    assert len({s['render.coverage.frame_sequence'] for s in reports}) == len(reports)
    check_instruments([s['image'] for s in reports])
    return reports


def verify(directory):
    log = (directory / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert log.count('DEBUG_CONTROL start ok') == 1
    assert log.count('DEBUG_CONTROL mouse right queued') == 2
    keys = re.findall(r'DEBUG_CONTROL ui key scheduled key=(\w+)', log)
    assert keys == 'j n enter t h h j down enter j up enter 0 g j down enter g u e'.split(), keys
    for cmd in ('teleport', 'surface ', 'fly ', 'ship enter', 'ship begin', 'ship fuel',
                'ship autopilot', 'ship land', 'load', 'marker add', 'marker target', 'block '):
        assert 'DEBUG_CONTROL ' + cmd not in log, cmd
    home, site = read_pins(log)
    leg = distance(home, site)
    assert 22000 < leg < 22500, leg
    reports = read_reports(directory)
    track = [tuple(map(float, s['player.position'].split(','))) for s in reports]
    assert distance(track[0], home) < .02 and 8 < distance(track[2], home) < 12
    assert track[2:7] == [track[2]] * 5
    assert all(27 < float(r['camera.fov_y_degrees']) < 29 for r in reports[3:5])
    assert float(reports[2]['camera.fov_y_degrees']) > 80
    assert float(reports[4]['player.pitch_radians']) > float(reports[3]['player.pitch_radians'])
    assert [s['player.driving'] == 'true' for s in reports] == [False]*7 + [True]*12 + [False]*2
    assert [int(s['ship.contacts']) for s in reports] == [0]*18 + [1]*3

    # Great-circle checks use the recorded pins, independently of the flight HUD.
    route = [distance(p, site) for p in track[7:12]]
    back = [distance(p, home) for p in track[12:16]]
    assert all(a > b for a, b in zip(route, route[1:])) and route[-1] <= 5, route
    assert all(a > b for a, b in zip(back, back[1:])) and back[-1] <= 5, back
    assert track[8][1] > 2399 and track[10][1] > track[8][1] + 1000
    assert track[11] == track[12] and track[11][1] > track[10][1]
    speeds = [float(s['ship.speed']) for s in reports]
    assert speeds[9] > 250 and speeds[11] == speeds[12] == 0
    assert speeds[13] > speeds[14] > 0 and speeds[15] == 0
    fuel = [float(s['ship.fuel']) for s in reports]
    assert all(a >= b for a, b in zip(fuel, fuel[1:])) and fuel[0] > fuel[11] > fuel[-1] > 0
    travel = [float(s['ship.travelled']) for s in reports]
    assert all(a <= b for a, b in zip(travel, travel[1:]))
    assert travel[11] > leg and travel[15] > travel[11] + leg

    # The return marker is the first step of the walk. The landing site is
    # the separate spot where the player deployed the ship during the walk.
    assert distance(track[7], track[18]) < .3 and distance(home, track[18]) > 4
    assert track[16][1] > track[17][1] > track[18][1] and speeds[18] == 0
    assert all(distance(p, track[18]) < .02 for p in track[16:18])
    assert distance(home, track[-1]) < 1 and abs(track[-1][1] - track[0][1]) < .1
    print(f'Ring {leg:.1f} m away, arrival offsets {route[-1]:.2f}/{back[-1]:.2f} m, '
          f'flight {travel[-1]:.1f} m, walked back to {distance(home, track[-1]):.2f} m '
          f'from the start with {fuel[-1]:.2f} fuel')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        run = Path(sys.argv[1])
    else:
        run = Path(tempfile.mkdtemp(prefix='planet-discovery-'))
        subprocess.run(['scripts/run-scene.sh', '--scene-file', 'docs/visual/planet-discovery.dsl',
                        '--run-dir', run, '--resolution', '1280x720', '--timeout', '1800', '--no-trace'], check=True)
    verify(run)
