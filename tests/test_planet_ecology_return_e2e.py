"""Check the two ecology waits and the independent user pause in a frame trace."""
import argparse
from itertools import groupby
import json
from pathlib import Path


def verify(run: Path):
    if not __debug__:
        raise ValueError('run without -O to enable trace assertions')
    assert 'DEBUG_SCRIPT exit code=0' in (run / 'game.log').read_text(), run
    records = [json.loads(line) for line in (run / 'trace.jsonl').read_text().splitlines()]
    assert records and records[0]['type'] == 'start' and records[-1]['type'] == 'stop', run
    mode = records[0]['mode']
    assert mode in ('simulate', 'render'), mode
    frames = [r for r in records if r['type'] == 'sample']
    assert frames and records[-1]['frame'] == len(frames), run
    waits = 0
    crossing = []
    remaining_inputs = []
    previous = None
    for number, row in enumerate(frames, 1):
        assert row['frame'] == number and row['mode'] == mode, number
        assert (row['render'] is None) == (mode == 'simulate'), number
        assert (row['coverage'] is None) == (mode == 'simulate'), number
        assert (row['target']['invisible'] is None) == (mode == 'simulate'), number
        assert ('render_main_cpu_ms' in row['timing']) == (mode == 'render'), number
        s = row['simulation']
        reason = s['pause_reason']
        steps = row['timing']['simulation_steps']
        assert steps == (1 if reason == 'none' else 0), (number, steps, reason)
        if previous is None:
            assert s['tick'] == steps, number
        else:
            before = previous['simulation']
            assert s['tick'] == before['tick'] + steps, (number, before, s)
            if reason != 'none':
                for field in ('position', 'input_frames'):
                    assert row['player'][field] == previous['player'][field], (number, field)
                if before['pause_reason'] == reason:
                    assert s['elapsed_seconds'] == before['elapsed_seconds'], (number, s)
            elif previous['player']['input_frames']:
                # A repeated count is legitimate only while the clock is held.
                # In particular, the first resumed tick must move the player.
                remaining = previous['player']['input_frames']
                assert row['player']['input_frames'] == remaining - 1, (number, remaining)
                assert row['player']['position'][0] != previous['player']['position'][0], number
        if reason == 'ecology':
            waits += 1
            assert row['ecology_population']['batch_count'] > 0, number
        assert s['catchup_pending'] == (reason == 'ecology'), (number, s)
        assert s['ecology_wait_frames'] == waits, (number, s)
        expected_time = (192 if waits else 0) + s['tick'] / 60
        assert abs(s['elapsed_seconds'] - expected_time) < 1.e-5, (number, s)
        remaining_inputs.append(row['player']['input_frames'])
        if s['post_motion_pending_steps']:
            assert steps == s['post_motion_pending_steps'] == 1, (number, s)
            assert previous and previous['player']['position'][0] < 0
            assert row['player']['position'][0] >= 0 and row['player']['input_frames'] > 0
            crossing.append(number)
        previous = row

    # The clock jump causes the first wait. The second must follow a completed
    # motion step across the old boundary, with no skipped or replayed input.
    phases = [(reason, list(group)) for reason, group in
              groupby(frames, key=lambda row: row['simulation']['pause_reason'])]
    if phases[0][0] == 'terrain_arrival':
        assert all(row['simulation']['tick'] == 0 for row in phases[0][1])
        phases.pop(0)
    reasons = [reason for reason, _ in phases]
    assert reasons == ['none', 'ecology', 'none', 'paused', 'none', 'ecology', 'none'], reasons
    assert crossing == [phases[5][1][0]['frame'] - 1], crossing
    assert phases[1][1][0]['player']['position'][0] < 0
    assert frames[-1]['player']['position'][0] > 1
    changes = [value for value, _ in groupby(remaining_inputs)]
    assert changes == [0, *range(15, -1, -1), *range(29, -1, -1)], changes
    print(f'{mode} frames={len(frames)} ecology_wait_frames={waits} '
          f'user_pause_frames={len(phases[3][1])} crossing_frame={crossing[0]}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    verify(parser.parse_args().run)
