"""Match each capture and verify coverage from first boarding through the final walk."""
from pathlib import Path
import json
import subprocess
import argparse
import tempfile


def read_reports(run):
    reports = {}
    for file in sorted((run / 'screenshots').glob('*.txt')):
        data = dict(line.split('=', 1) for line in file.read_text().splitlines() if '=' in line)
        sequence = int(data['render.coverage.frame_sequence'])
        assert sequence not in reports, (sequence, file)
        reports[sequence] = data
    return reports


def compare_capture(report, ship, coverage):
    for key, value in coverage.items():
        assert int(report['render.coverage.' + key]) == value, (coverage['frame_sequence'], key)
    assert abs(float(report['ship.travelled']) - ship['travelled']) < 1.e-4
    assert int(report['ship.contacts']) == ship['contacts']
    assert int(report['ship.waits']) == ship['waits']
    assert (report['player.driving'] == 'true') == ship['driving']
    assert (report['camera.inside_solid'] == 'true') == ship['inside_solid']


def verify(run, *, expected_captures=22, flights=1):
    reports = read_reports(run)
    assert len(reports) == expected_captures, (run, len(reports))
    assert 'DEBUG_SCRIPT exit code=0' in (run / 'game.log').read_text()
    frames = driving = after_exit = 0
    previous_driving = False
    legs = []
    peaks = dict.fromkeys(('live_local', 'live_backup', 'live_pending', 'live_changes',
                           'target_missing_sections', 'main_target_lod_missing_sections'), 0)
    with (run / 'trace.jsonl').open() as trace:
        for line in trace:
            record = json.loads(line)
            if record['type'] != 'sample':
                continue
            frames += 1
            assert record['frame'] == frames, (frames, record['frame'])
            ship, draw = record['flight'], record['coverage']
            report = reports.pop(draw['frame_sequence'], None)
            if report is not None:
                compare_capture(report, ship, draw)
            if ship['driving']:
                if not previous_driving:
                    legs.append((0, 0))
                    assert len(legs) <= flights, frames
                driving += 1
                distance, contacts = legs[-1]
                assert distance <= ship['travelled'], frames
                assert contacts <= ship['contacts'] <= 1, frames
                legs[-1] = ship['travelled'], ship['contacts']
            elif driving:
                if previous_driving:
                    assert legs[-1][1] == 1, (frames, legs)
                after_exit += 1
            else:
                # Scene setup may include a cold move to the rock's underside.
                continue
            previous_driving = ship['driving']
            assert not ship['inside_solid'] and ship['waits'] == 0, (frames, ship)
            for key in ('live_missing', 'live_duplicates', 'far_missing', 'monument_missing'):
                assert draw[key] == 0, (frames, key, draw[key])
            assigned = draw['live_local'] + draw['live_backup'] + draw['live_pending']
            assert draw['live_requested'] == assigned, (frames, draw)
            for key in peaks:
                peaks[key] = max(peaks[key], draw[key])
    assert record['type'] == 'stop' and record['frame'] == frames
    assert not reports, list(reports)
    assert driving > 100 and after_exit > 0 and not previous_driving
    assert len(legs) == flights and peaks['live_local'] > 0 and peaks['live_backup'] > 0
    if flights == 1:
        assert 6640 < legs[0][0] < 6850
    print(f'{driving} piloted frames, {after_exit} on foot, landings: {len(legs)}, '
          f'{expected_captures} matched captures')
    print('Peak counts', peaks)


if __name__ == '__main__':
    routes = {'shelf': ('shelf-flight', 22, 1), 'expedition': ('expedition', 76, 2),
              'grand': ('grand-expedition', 93, 2)}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', nargs='?', type=Path, help='existing run with --trace-frames')
    parser.add_argument('--route', choices=routes, default='shelf')
    args = parser.parse_args()
    scene, captures, flights = routes[args.route]
    directory = args.run
    if directory is None:
        directory = Path(tempfile.mkdtemp(prefix='planet-flight-trace-'))
        subprocess.run(['scripts/run-scene.sh', '--trace-frames', '--scene-file',
                        f'docs/visual/planet-{scene}.dsl', '--run-dir', directory,
                        '--timeout', '2200' if flights == 2 else '900'], check=True)
    verify(directory, expected_captures=captures, flights=flights)
