"""Check first terrain at spawn, after a distant jump, and after loading a save."""
import argparse
from itertools import groupby
import json
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageFilter

from test_planet_flight_trace_e2e import compare_capture


def openings(image):
    """Count broad sky patches inside the ocean and two opaque shelf faces."""
    assert image.size == (1280, 720), image.size
    results = []
    for box, water in [((12, 502, 160, 591), True), ((354, 67, 451, 119), False),
                       ((169, 21, 218, 77), False)]:
        region = image.crop(box)
        raw = region.tobytes()
        mask = Image.new('L', region.size)
        pixels = zip(raw[::3], raw[1::3], raw[2::3])
        if water:
            sky = (r > 125 and g > 150 and b > 175 for r, g, b in pixels)
        else:
            sky = (b - r > 49 and b > 121 for r, g, b in pixels)
        mask.putdata([255 if open_sky else 0 for open_sky in sky])
        count = mask.filter(ImageFilter.MinFilter(3)).histogram()[255]
        results.append(count / (region.width * region.height))
    return results


def verify_trace(root):
    samples = []
    with (root / 'trace.jsonl').open() as trace:
        for line in trace:
            record = json.loads(line)
            if record['type'] != 'sample':
                continue
            assert record['frame'] == len(samples) + 1
            draw, ship = record['coverage'], record['flight']
            assert not (draw['far_missing'] or draw['live_missing'] or draw['live_duplicates']), draw
            assert draw['live_requested'] == sum(draw['live_' + k] for k in ('local', 'backup', 'pending'))
            assert not (ship['contacts'] or ship['waits']), ship
            if draw['far_published'] or record['focus']['surface_ready']:
                assert not ship['inside_solid'], ship
            samples.append(record)
    assert record['type'] == 'stop' and record['frame'] == len(samples)
    groups = [(ready, list(group)) for ready, group in groupby(
        samples, lambda s: s['coverage']['far_published'] > 0)]
    assert [ready for ready, _ in groups] == [False, True] * 3, root
    for stage, (_, cold), (_, visible) in zip(('spawn', 'jump', 'load'), groups[::2], groups[1::2]):
        assert all(s['coverage']['far_pending'] for s in cold), stage
        assert all(s['render']['paused'] for s in cold), stage
        first = visible[0]
        # The renderer discovers a distant jump on the placement frame.
        # A new world and a loaded save already have reset coverage then.
        if stage != 'jump':
            assert cold[0]['timing']['simulation_steps'] == 0, stage
        for before, after in zip(cold, cold[1:] + [first]):
            assert after['timing']['simulation_steps'] == 0, (stage, after['frame'])
            assert before['player']['position'] == after['player']['position'], stage
            assert before['player']['velocity'] == after['player']['velocity'], stage
        assert first['coverage']['far_pending'] > 0, stage
        delay = first['elapsed_real_ms'] - cold[0]['elapsed_real_ms']
        print(stage, len(cold), 'transition frames, first cover at frame', first['frame'],
              f'after {delay:.1f} ms from the first transition frame')
    spawn = groups[0][1] + groups[1][1]
    assert spawn[0]['player']['position'][::2] != spawn[-1]['player']['position'][::2]
    flight = groups[2][1] + groups[3][1]
    distances = [s['flight']['travelled'] for s in flight if s['flight']['driving']]
    assert distances == sorted(distances), distances[-5:]
    assert sum(b > a for a, b in zip(distances, distances[1:])) >= 59
    return samples


def verify(root):
    log = (root / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and log.count('surface address ok') == 1, root
    samples = iter(verify_trace(root))
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 8, (root, len(reports))
    for i, path in enumerate(reports):
        state = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        # Coverage sequence numbers restart after load. Match in playback order.
        seq = int(state['render.coverage.frame_sequence'])
        sample = next(s for s in samples if s['coverage']['frame_sequence'] == seq)
        compare_capture(state, sample['flight'], sample['coverage'])
        draw = sample['coverage']
        assert state['world.seed'] == '1448040515', path
        with Image.open(path.with_suffix('.png')) as png:
            image = png.convert('RGB')
        if i in (0, 5):
            assert draw['far_pending'] and not draw['far_published'], path
            assert state['render.coverage.far_draws'] == state['render.coverage.far_water'] == '0', path
            # The full-screen transition has a dark gradient and a readable label.
            assert image.crop((0, 0, 1280, 300)).convert('L').getextrema()[1] < 95, path
            assert image.crop((480, 332, 800, 360)).convert('L').getextrema()[1] > 210, path
            continue
        assert draw['far_published'] and int(state['render.coverage.far_draws']) > 0, path
        if i in (1, 6):
            assert draw['far_pending'] > 0, path
        if i in (4, 7):
            assert not (draw['far_pending'] or draw['live_pending']), path
        if i in (2, 3, 4):
            assert int(state['render.coverage.far_water']) > 0, path
            assert 15 < float(state['ship.travelled']) < 18, path
            position = tuple(map(float, state['camera.position'].split(',')))
            assert all(abs(a - b) < .1 for a, b in zip(position, (-126457.95, 1680.55, -82153.74)))
            assert abs(float(state['camera.fov_y_degrees']) - 90) < .1, path
            assert (state['camera.photo'] == 'true') == (i != 2), path
            holes = openings(image)
            assert max(holes) < .02, (path, holes)
    print('Matched all eight screenshots and their draw counters')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, nargs='?', help='existing run with --trace-frames')
    args = parser.parse_args()
    if args.run is None:
        directory = Path(tempfile.mkdtemp(prefix='planet-first-cover-'))
        args.run = directory / 'run'
        subprocess.run(['scripts/run-scene.sh', '--trace-frames', '--scene-file',
                        'docs/visual/planet-first-cover.dsl', '--run-dir', args.run,
                        '--timeout', '900'], env={**os.environ, 'XDG_CACHE_HOME': str(directory)}, check=True)
    verify(args.run)
