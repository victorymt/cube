"""Audit consecutive live clay frames, or replay the high-shelf cruise."""
import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageFilter


GROUND = (8, 512, 1272, 712)
SKY = (10, 15)
BLOCK = 8


def frame_report(path):
    return dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)


def exposed_sky(floor, sky):
    # Terrain may have the same shade as the sky at isolated pixels. Count
    # centers of uniform 3x3 sky patches inside a known occluded rectangle.
    mask = floor.point(lambda value: 255 if value == sky else 0)
    return mask.filter(ImageFilter.MinFilter(3)).histogram()[255]


def shelf_steps(floor):
    # Keep the original dark area measurement for comparison. On a steep
    # slope the wall itself is dark even with one-block cells. The lit treads
    # there expose coarse steps just as dark risers do on a sunlit shelf.
    dark = floor.point(lambda value: 255 if value < 135 else 0)
    dark_area = dark.filter(ImageFilter.BoxBlur(2 * BLOCK)).point(lambda v: 255 if v >= 128 else 0)
    count = dark.histogram()[255]
    raw = dark.filter(ImageFilter.MinFilter(5)).histogram()[255]
    result = {'dark_pixels': count, 'wide_fraction': raw / max(1, count)}
    for label, steps in (('riser', ImageChops.subtract(dark, dark_area)),
                         ('tread', ImageChops.subtract(dark_area, dark))):
        total = steps.histogram()[255]
        thick = steps.filter(ImageFilter.MinFilter(5)).histogram()[255]
        result[label + '_pixels'] = total
        result['wide_' + label + '_fraction'] = thick / max(1, total)
    return result


def flash_peak(previous, current, following, ground=None):
    # Each sample is an 8x8 block. Allow a moving edge to shift two samples
    # in either direction. Only a transient that is darker or brighter than
    # BOTH surrounding neighborhoods counts as a flash.
    low = ImageChops.darker(previous, following).filter(ImageFilter.MinFilter(5))
    high = ImageChops.lighter(previous, following).filter(ImageFilter.MaxFilter(5))
    residual = ImageChops.lighter(ImageChops.subtract(low, current),
                                  ImageChops.subtract(current, high))
    # A moving edge may enter the rectangle from just outside it. Use its
    # real neighbors for both filters before restricting the scored blocks.
    blurred = residual.filter(ImageFilter.BoxBlur(1))
    if ground is not None:
        left, top, right, bottom = ground
        blurred = blurred.crop((left // BLOCK, top // BLOCK,
                                (right + BLOCK - 1) // BLOCK, (bottom + BLOCK - 1) // BLOCK))
    return blurred.getextrema()[1]


def self_test():
    floor = Image.new('L', (240, 192), 70)
    floor.paste(203, (12, 14, 13, 15))
    assert exposed_sky(floor, 203) == 0
    floor.paste(203, (30, 48, 38, 56))
    assert exposed_sky(floor, 203) == 36
    # Coarsen only one slope at a time. Neither polarity may hide the other.
    for riser, tread in ((2, 2), (8, 2), (2, 8)):
        shelf = Image.new('L', (512, 192), 216)
        shelf.paste(80, (256, 0, 512, 192))
        for top in range(12, 192, 32):
            shelf.paste(80, (0, top, 256, top + riser))
            shelf.paste(216, (256, top, 512, top + tread))
        counts = shelf_steps(shelf)
        assert (counts['wide_riser_fraction'] < .04) == (riser == 2), counts
        assert (counts['wide_tread_fraction'] < .04) == (tread == 2), counts
    # A block moving through the corner has real neighbors outside the
    # scored region. A true isolated blink at that same corner must fail.
    corner = (40, 40, 120, 120)
    entering = []
    for left, top in ((3, 14), (5, 14), (5, 16)):
        patch = Image.new('L', (20, 20), 216)
        patch.paste(80, (left, top, left + 2, top + 2))
        entering.append(patch)
    assert flash_peak(*entering, corner) == 0
    clear = Image.new('L', (20, 20), 216)
    assert flash_peak(clear, entering[1], clear, corner) >= 35
    moving = []
    for left in (56, 64, 72):
        band = Image.new('L', (240, 192), 130)
        band.paste(220, (left, 8, left + 40, 176))
        moving.append(band.reduce(8))
    assert flash_peak(*moving) == 0
    for shade in (0, 255):
        changed = moving[1].copy()
        changed.paste(shade, (20, 6, 24, 10))
        assert flash_peak(moving[0], changed, moving[2]) >= 120


def audit(paths, ground=GROUND, sky=SKY, shelf=False):
    """Require consecutive frames. Choose a guaranteed solid region and open sky."""
    assert len(paths) >= 3
    rows, frames = [], []
    for path in paths:
        state = frame_report(path)
        assert state['render.debug_mode'] == 'clay' and state['camera.inside_solid'] == 'false', path
        keys = ('frame_sequence', 'live_requested', 'live_local', 'live_backup', 'live_pending',
                'live_changes', 'live_missing', 'live_duplicates', 'far_pending', 'far_missing',
                'far_draws', 'main_drawn_sections')
        row = {key: int(state['render.coverage.' + key]) for key in keys}
        assert not (row['live_missing'] or row['live_duplicates'] or row['far_missing']), path
        assert row['live_requested'] == row['live_local'] + row['live_backup'] + row['live_pending'], path
        if rows:
            assert row['frame_sequence'] == rows[-1]['frame_sequence'] + 1, (path, 'frame gap')
        with Image.open(path.with_suffix('.png')) as image:
            if shelf:
                assert image.size == (1280, 720), (path, image.size)
            left, top, right, bottom = ground
            assert 0 <= left < right <= image.width and 0 <= top < bottom <= image.height
            assert 1 <= sky[0] < image.width - 1 and 1 <= sky[1] < image.height - 1
            r, g, b = image.convert('RGB').split()
            assert not ImageChops.difference(r, g).getbbox() and not ImageChops.difference(r, b).getbbox(), path
            x, y = sky
            low, high = r.crop((x-1, y-1, x+2, y+2)).getextrema()
            assert low == high, (path, 'sky reference is not uniform')
            floor = r.crop(ground)
            row['exposed_sky'] = exposed_sky(floor, low)
            if shelf:
                row.update(shelf_steps(floor))
            frames.append(r.reduce(BLOCK))
        row['flash_peak'] = None  # The two ends have only one neighbor.
        rows.append(row)
        if len(frames) == 3:
            rows[-2]['flash_peak'] = flash_peak(*frames, ground)
            frames.pop(0)
    return rows


def verify_shelf(root, reports, acceleration, cruise):
    log = (root / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and log.count('surface address ok') == 1, root
    states = [frame_report(path) for path in reports]
    for path, state in zip(reports, states):
        assert state['world.seed'] == '1448040515' and state['weather.name'] == 'Clear', path
        assert state['ship.waits'] == state['ship.contacts'] == '0', path
        assert state['camera.inside_solid'] == state['camera.third_person'] == 'false', path
        x, y, z = map(float, state['camera.position'].split(','))
        assert 3600 < y < 3620 and abs(x + 125241.73) < .1, path
        assert tuple(map(float, state['camera.target'].split(','))) == (x, y, z + 1024), path
    start, stop, settled = states[0], states[-2], states[-1]
    assert float(start['ship.travelled']) == float(stop['ship.speed']) == float(settled['ship.speed']) == 0
    assert stop['camera.position'] == settled['camera.position'] and float(stop['ship.travelled']) > 730
    for state in (start, settled):
        assert state['render.coverage.live_pending'] == state['render.coverage.far_pending'] == '0'
    speeds = [float(state['ship.speed']) for state in states[1:9]]
    assert speeds[0] < speeds[-1] and speeds == sorted(speeds)
    distances = [float(state['ship.travelled']) for state in states[9:33]]
    assert 410 < distances[0] < 435 and 60 < distances[-1] - distances[0] < 62
    assert all(2.6 < b - a < 2.7 for a, b in zip(distances, distances[1:]))
    for state in states[9:33]:
        assert float(state['ship.speed']) == 160 and abs(float(state['camera.fov_y_degrees']) - 102) < .1
    assert all(row['live_requested'] and row['far_draws'] for row in acceleration + cruise)
    assert acceleration[-1]['live_requested'] < acceleration[0]['live_requested']
    assert any(row['live_backup'] for row in acceleration), (root, 'no exact backup during acceleration')
    # While streaming catches up at cruise speed the horizon may cover
    # every live column. Inspect the visible relief even during that interval.
    assert min(row['dark_pixels'] for row in cruise) > 15000, (root, 'shelf side walls missing')
    assert min(row['riser_pixels'] + row['tread_pixels'] for row in cruise) > 15000, (root, 'missing steps')
    raw = median(row['wide_fraction'] for row in cruise)
    print(f'Cruise median fraction of wide dark faces {raw:.2%}')
    for label in ('riser', 'tread'):
        assert min(row[label + '_pixels'] for row in cruise) > 0, (root, 'missing ' + label)
        wide = median(row['wide_' + label + '_fraction'] for row in cruise)
        print(f'Cruise median wide {label} fraction {wide:.2%}')
        assert wide < .04, (root, 'coarse shelf ' + label, wide)


def verify(root, burst=None, ground=GROUND, sky=SKY, output=None):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    if burst is None:
        assert len(reports) == 35, (root, len(reports))
        assert tuple(ground) == GROUND and tuple(sky) == SKY, 'custom regions require --burst'
    series = []
    for first, count in ([burst] if burst else [(1, 8), (9, 24)]):
        assert first >= 0 and count >= 3 and first + count <= len(reports), root
        paths = reports[first:first+count]
        rows = audit(paths, ground, sky, shelf=burst is None)
        series.append(rows)
        print('reports', first, 'through', first + count - 1, 'max flash',
              max(r['flash_peak'] or 0 for r in rows),
              'min active columns', min(r['live_local'] + r['live_backup'] for r in rows))
    if output:
        with output.open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=series[0][0].keys())
            writer.writeheader()
            for rows in series:
                writer.writerows(rows)
    for rows in series:
        for row in rows:
            assert row['exposed_sky'] == 0 and (row['flash_peak'] or 0) < 35, (root, row)
    if burst is None:
        verify_shelf(root, reports, *series)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, nargs='?')
    parser.add_argument('--burst', nargs=2, type=int, metavar=('FIRST', 'COUNT'),
                        help='audit a different consecutive burst, starting at zero-based report FIRST')
    parser.add_argument('--ground', nargs=4, type=int, default=GROUND, metavar=('LEFT', 'TOP', 'RIGHT', 'BOTTOM'))
    parser.add_argument('--sky', nargs=2, type=int, default=SKY, metavar=('X', 'Y'))
    parser.add_argument('--csv', type=Path)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    self_test()
    if not args.self_test:
        if args.run is None:
            args.run = Path(tempfile.mkdtemp(prefix='planet-horizon-flight-'))
            subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                            'docs/visual/planet-horizon-flight.dsl', '--run-dir', args.run,
                            '--timeout', '600'], check=True)
        verify(args.run, args.burst, args.ground, args.sky, args.csv)
