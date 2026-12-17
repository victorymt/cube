"""Project the visual expedition into a real windowless round trip.

Use --emit to generate the script, run it with scripts/run-scene.sh --simulate
--trace-frames --chunk-workers 2, then use --check on that run directory.
For archived evidence, trace.jsonl.zst is also supported via zstd.
"""
from collections import Counter
from contextlib import contextmanager
from math import cos, hypot
from pathlib import Path
import argparse
import json
import re
import subprocess


SCENE = Path(__file__).resolve().parents[1] / 'docs/visual/planet-grand-expedition.dsl'
VISUAL = re.compile(
    r'render\.coverage\.(far_missing|live_missing|monument_missing|far_pending|'
    r'live_pending|target_missing_sections) == 0|'
    r'render\.coverage\.(monument_parts|far_patches) > 0|'
    r'render\.coverage\.far_faces == 63|render\.debug_mode == "clay"')


def require(value, message):
    if not value:
        raise ValueError(message)


def project(command):
    # Each statement occupies a debug step, including a screenshot request.
    if command == 'screenshot':
        return 'status'
    if command in {'render pick 640 360', 'render debug clay', 'render debug final'}:
        return 'assert debug.simulate'
    if command.startswith('#'):
        return command
    require(not command.startswith(('render ', 'screenshot ')), command)
    if 'render.' not in command:
        return command
    match = re.fullmatch(r'(assert |wait until )(.+?)( timeout [0-9]+)?', command)
    require(match and '||' not in command, f'unsupported graphics statement {command!r}')
    prefix, expr, timeout = match.groups()
    kept = [part for part in expr.split(' && ') if not VISUAL.fullmatch(part)]
    require(all('render.' not in part for part in kept), f'unknown render field {command!r}')
    if not kept:
        return 'assert debug.simulate'
    return prefix + ' && '.join(kept) + (timeout or '')


def project_dsl(source):
    # let is immutable. Expand only the fixed-duration approach and return
    # loops. A repeat header consumes one step, loop boundaries consume none.
    def unroll(match):
        return 'assert debug.simulate\n' + int(match[1]) * match[2]

    fixed = r'^repeat (\d+) \{\n((?: +wait frames \d+\n)(?: +[^{}\n]+\n)+)\}\n'
    lines = []
    for i, line in enumerate(re.sub(fixed, unroll, source, flags=re.M).splitlines()):
        indent = line[:len(line) - len(line.lstrip())]
        command = project(line.strip())
        if command.startswith('cell inspect address '):
            # Stationary reads include the snowy shoulder outside the ship's
            # collision column. Wait for nearby terrain before reading it.
            lines.append(indent + 'wait until stream.cube.admitted > 0 && '
                         'stream.cube.ready == stream.cube.admitted timeout 36000')
        if command.startswith('wait until '):
            # The timeout counts debug frames even when terrain halts motion.
            command = re.sub(r' timeout \d+$', ' timeout 36000', command)
        if command.startswith('wait frames ') and int(command.split()[-1]) >= 90:
            # let executes at T, the wait finishes at T+N. The next command
            # runs one step later, matching wait frames N without pauses.
            duration = int(command.split()[-1])
            lines.append(indent + f'let due{i} = debug.simulation_tick + {duration}')
            command = f'wait until debug.simulation_tick >= due{i} timeout 36000'
        lines.append(indent + command)
    return '\n'.join(lines) + '\n'


@contextmanager
def trace_lines(run):
    trace = run / 'trace.jsonl'
    if trace.is_file():
        with trace.open('rb') as stream:
            yield stream
    else:
        with subprocess.Popen(['zstd', '-qdc', run / 'trace.jsonl.zst'],
                              stdout=subprocess.PIPE) as proc:
            yield proc.stdout
            require(proc.wait() == 0, 'invalid compressed trace')


def fields(line):
    return dict(re.findall(r'([a-z_]+)=([^\s]+)', line))


def validate_log(run, script):
    meta = dict(line.split('=', 1) for line in (run / 'manifest.txt').read_text().splitlines())
    expected = dict(ok='true', status='0', window_mode='simulate', backend='none',
                    framebuffer='0x0', renderer='none', trace_frames='1', chunk_workers='2',
                    capture_count='0', report_count='0', expects_capture='0')
    for key, value in expected.items():
        require(meta.get(key) == value, f'{key} expected {value}')
    require((run / 'scene.dsl').read_text() == script, 'scene differs from source projection')
    log = (run / 'game.log').read_text()
    for command in ('teleport', 'surface ', 'ship begin', 'ship enter', 'ship refuel', 'load', 'fly on'):
        require('DEBUG_CONTROL ' + command not in log, f'route bypass via {command}')
    require(log.count('DEBUG_CONTROL ship exit ok') == 2 and
            log.count('DEBUG_CONTROL mouse right queued') == 3 and
            'DEBUG_SCRIPT exit code=0' in log and 'DEBUG_SCRIPT error' not in log,
            'incomplete deploy, boarding, disembark or script run')
    expected_cells = re.findall(r'cell inspect address ([0-9 ]+)\nassert cell\.known && '
                                r'cell\.block == "([A-Za-z]+)"', script)
    cells = [fields(s) for s in log.splitlines() if s.startswith('DEBUG_CONTROL cell inspect ')]
    require(len(cells) == len(expected_cells) == 12, 'expected twelve terrain reads')
    for cell, (address, block) in zip(cells, expected_cells):
        require(cell['address'] == address.replace(' ', ',') and cell['known'] == '1' and
                cell['block'] == f'"{block}"', f'wrong terrain at {address}')
    stops = [fields(s) for s in log.splitlines() if s.startswith('GAME_SIMULATE stopped ')]
    require(len(stops) == 1, 'missing or duplicate simulation stop')
    stop = stops[0]
    # The debug counter includes the commands leading up to start. The playing
    # trace begins on the following update. status runs before its update.
    commands = [s.strip() for s in script.splitlines() if s.strip() and not s.lstrip().startswith('#')]
    offset = commands.index('start') + 1
    states = [fields(s) for s in log.splitlines() if s.startswith('DEBUG_CONTROL status ')]
    require(len(states) == 93, 'expected one status per capture')
    checkpoints = {int(s['debug_frame']) - offset: s for s in states}
    require(len(checkpoints) == len(states), 'duplicate status frame')
    return checkpoints, int(stop['frames']) - offset, int(stop['ticks'])


def verify_status(status, before):
    require(status['simulate'] == '1' and status['chunk_workers'].split(',')[:2] == ['2', '2'],
            'wrong simulation or worker mode')
    require(int(status['simulation_tick']) == before['simulation']['tick'] and
            int(status['ship_driving']) == before['flight']['driving'], 'wrong status tick or driver')
    for key in ('position', 'velocity'):
        require(list(map(float, status[key].split(','))) == before['player'][key],
                f'wrong status {key} at {before["frame"]}')


def read_route(lines, checkpoints, frames, ticks):
    previous = None
    frame = tick = 0
    pauses = Counter()
    samples, events = [], []
    require(json.loads(next(lines))['type'] == 'start', 'missing trace start')
    for line in lines:
        row = json.loads(line)
        if row['type'] == 'event':
            continue
        if row['type'] == 'stop':
            require(row['frame'] == frame == frames and tick == ticks and not checkpoints,
                    'incomplete trace or missing checkpoints')
            require(next(lines, None) is None, 'trailing trace records')
            return samples, events, pauses
        frame += 1
        require(row['type'] == 'sample' and row['frame'] == frame and row['mode'] == 'simulate'
                and row['dimension'] == 'home' and row['seed'] == 1448040515, f'bad frame {frame}')
        require(row['render'] is None and row['coverage'] is None and not any(
            row['stream'][k] for k in ('pending_mesh', 'mesh_submitted', 'mesh_completed',
                                        'mesh_uploaded', 'mesh_canceled')), f'render work at {frame}')
        step = row['timing']['simulation_steps']
        clock = row['simulation']
        tick += step
        reason = clock['pause_reason']
        require(step in (0, 1) and tick == clock['tick'] and
                (reason == 'none' if step else reason in ('terrain_arrival', 'ecology')),
                f'invalid clock at {frame}')
        if not step:
            pauses[reason] += 1
        ship, player = row['flight'], row['player']
        before = previous['flight'] if previous else None
        driving = ship['driving']
        if frame in checkpoints:
            verify_status(checkpoints.pop(frame), previous)
            samples.append(row)
        if before and before['driving'] != driving:
            events.append('board' if driving else 'walk')
            require(row['focus']['surface_ready'] and not ship['speed'], f'unsafe transfer at {frame}')
        elif events:
            require(ship['travelled'] >= before['travelled'] and
                    before['contacts'] <= ship['contacts'] <= 1, f'counters reset at {frame}')
            if ship['contacts'] != before['contacts']:
                events.append('contact')
                require(driving and player['on_ground'] and row['focus']['surface_ready'] and
                        not ship['speed'], f'unsafe landing at {frame}')
            if not step:
                require(player['position'] == previous['player']['position'] and
                        ship['travelled'] == before['travelled'], f'moved while paused at {frame}')
        if events:
            require(not ship['waits'] and not ship['inside_solid'], f'collision failure at {frame}')
            if not driving:
                require(player['on_ground'] and row['focus']['surface_ready'], f'unsafe walk at {frame}')
        previous = row
    raise ValueError('missing trace stop')


def verify_route(samples, events):
    require(len(samples) == 93, 'incomplete expedition')
    require(events == ['board', 'contact', 'walk'] * 2, f'unexpected flight events {events}')
    # One-based indices are capture numbers in the source DSL, including clay.
    point = {i: row['player']['position'] for i, row in enumerate(samples, 1)}
    ship = {i: row['flight'] for i, row in enumerate(samples, 1)}
    for i, flight in ship.items():
        require(flight['driving'] == (6 <= i <= 54 or 60 <= i <= 90), f'driver at {i}')
        require(flight['contacts'] == int(54 <= i <= 59 or i >= 90), f'contacts at {i}')
        if i > 1:
            require(flight['fuel'] <= ship[i-1]['fuel'], f'refuel at {i}')
    for i in (2, 14, 17, 20, 23, 26, 28, 31, 33, 38, 53, 58, 73, 93):
        require(point[i] == point[i-1] and ship[i]['speed'] == 0, f'moving at clay pair {i}')
    # Check the same bends and altitude bands as the graphical flight test.
    for i, x, y, z in ((12, 318510.62, 1630, 176460.56), (16, 322129.09, 1630, 176767.05),
                       (19, 325269.11, 3550, 177012.92), (22, 330975.3, 1690, 179909.45),
                       (25, 332487.78, 2013, 179993.52), (27, 333812.75, 3461, 180057.62),
                       (30, 335199.19, 7110, 179020.23)):
        u, h, v = point[i]
        require(ship[i]['speed'] == 0 and abs(h - y) < 15 and
                hypot((u - x) * cos(z / 166886.054), v - z) < 25,
                f'off course at {i}')
    require(point[12] == point[13] == point[15] and point[16][1] < point[18][1] < point[19][1],
            'island and cloud approach')
    gorge = ship[22]['travelled']
    lip = ship[27]['travelled']
    require(535 < ship[24]['travelled'] - gorge < 555 and ship[24]['speed'] > 110 and
            770 < ship[25]['travelled'] - gorge < 800 and 2350 < lip - gorge < 2390,
            'missed gorge approach')
    require(3000 <= ship[29]['travelled'] - lip < 3030 and ship[29]['speed'] > 240 and
            3840 < ship[30]['travelled'] - lip < 3890, 'summit crossing')
    require(30700 < ship[35]['travelled'] < 31200 and 34450 < ship[36]['travelled'] < 34850,
            'ring crossing')
    distance = ship[54]['travelled']
    require(44800 < distance == ship[59]['travelled'] < 45400, 'ring mileage')
    require(hypot((point[55][0]-point[56][0]) * cos(point[55][2] / 166886.054),
                  point[55][2]-point[56][2]) > 10, 'short walk inside ring')
    require(425 < ship[60]['travelled'] < ship[61]['travelled'] == ship[62]['travelled'] < 490,
            'ring departure')
    require(len({(point[i][0], point[i][2]) for i in range(62, 79)}) == 1, 'orbital drift')
    require(all(point[i][1] < point[i+1][1] for i in range(62, 72)) and
            all(point[i][1] > point[i+1][1] for i in range(73, 78)), 'orbital path')
    altitude = point[72][1]
    require(285000 < altitude < 380000 and 3000 < point[78][1] < 4500, 'orbit and return')
    vertical = 2 * altitude - point[62][1] - point[78][1]
    require(abs(ship[78]['travelled'] - ship[62]['travelled'] - vertical) < 2, 'vertical mileage')
    require(all(all(a > b for a, b in zip(point[i], point[i+1])) for i in range(78, 86)),
            'homeward heading')
    require(21000 < ship[87]['travelled'] - ship[78]['travelled'] < 22500, 'forest approach')
    descent = point[87][1] - point[90][1]
    require(ship[78]['travelled'] > 590000 and
            abs(ship[90]['travelled'] - ship[87]['travelled'] - descent) < 2, 'landing mileage')
    require(all(ship[i]['travelled'] == ship[90]['travelled'] for i in (91, 92, 93)),
            'ship moved after landing')

    def clearing(i, j):
        return hypot((point[i][0]-point[j][0])*0.543, point[i][2]-point[j][2])

    require(all(clearing(i, 7) < 1 for i in range(87, 91)) and
            all(point[i][1] > point[i+1][1] for i in range(87, 90)) and
            abs(point[90][1] - point[1][1]) < 0.1, 'landing pad')
    require(clearing(91, 1) > 2 and clearing(93, 1) < 1 and
            abs(point[93][1]-point[1][1]) < 0.1 and ship[93]['fuel'] > 1, 'walk home')
    return dict(ring_metres=distance, orbit_y=altitude, second_metres=ship[90]['travelled'],
                home_error_metres=clearing(93, 1), fuel=ship[93]['fuel'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=SCENE)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--emit', type=Path, help='write a fresh projected DSL file')
    mode.add_argument('--check', type=Path, help='read an existing simulated run')
    args = parser.parse_args()
    script = project_dsl(args.source.read_text())
    if args.emit:
        with args.emit.open('x') as target:
            target.write(script)
        return
    checkpoints, frames, ticks = validate_log(args.check, script)
    with trace_lines(args.check) as stream:
        samples, events, pauses = read_route(stream, checkpoints, frames, ticks)
    summary = verify_route(samples, events)
    print(json.dumps(dict(frames=frames, ticks=ticks, pauses=pauses,
                          checkpoints=len(samples), events=events, **summary), indent=2))


if __name__ == '__main__':
    main()
