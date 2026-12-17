"""Compare two completed run-scene.sh --trace-frames runs of the same DSL.

Pass the --simulate directory first and the hidden hardware run second.
Replays are offline. Timing, worker progress, mesh and draw counters are
deliberately absent from the physics comparison.
"""
import argparse
from collections import Counter
from contextlib import redirect_stdout
from dataclasses import dataclass
import hashlib
import io
import json
import math
from pathlib import Path
import re
import sys


SCENES = Path(__file__).resolve().parents[1] / 'docs/visual'
FLIGHT = 'planet-simulation-flight.dsl'
ECOLOGY = 'planet-ecology-return.dsl'
SEED = 1448040515

# All fields in these groups have stable semantics across both processes.
# Float values are printed to the same precision by the same executable.
FIELDS = {
    'simulation': {
        'tick': int, 'elapsed_seconds': float, 'catchup_pending': bool,
        'post_motion_pending_steps': int,
    },
    'player': {
        'position': (float,), 'velocity': (float,), 'yaw': float, 'pitch': float,
        'floating': int, 'on_ground': int, 'input_frames': int,
    },
    'flight': {
        'driving': bool, 'inside_solid': bool, 'travelled': float, 'contacts': int,
        'waits': int, 'fuel': float, 'speed': float, 'input_frames': int, 'mode': str,
    },
    'environment': {
        'water': (int,), 'water_depth': float, 'water_surface': float,
        'fluid_volume': int, 'fluid_surface': float, 'bathymetry': str,
        'seabed': int, 'water_column': int,
    },
    'ecology_population': {'region_count': int},
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f'duplicate key {key!r}')
        result[key] = value
    return result


def finite(text):
    value = float(text)
    require(math.isfinite(value), f'non-finite JSON number {text}')
    return value


def state(row):
    shared = {}
    for group, fields in FIELDS.items():
        for name, expected in fields.items():
            key = f'{group}.{name}'
            value = row[group][name]
            if isinstance(expected, tuple):
                valid = (type(value) is list and len(value) == 3 and
                         all(type(item) is expected[0] for item in value))
            else:
                valid = type(value) is expected
            require(valid, f'bad {key}={value!r}')
            shared[key] = value
    return shared


@dataclass
class Replay:
    manifest: dict
    commands: list
    ticks: dict
    holds: Counter
    frames: int


def read_trace(source, mode, trace_path, scene):
    frames = 0
    holds = Counter()
    ticks = {}
    events = []
    stopped = False
    for line_number, line in enumerate(source, 1):
        row = json.loads(line, object_pairs_hook=unique, parse_constant=finite,
                         parse_float=finite)
        where = f'{mode} line {line_number}'
        require(not stopped, f'{where} data after stop')
        require(type(row['version']) is int and row['version'] == 1, f'{where} version')
        kind = row['type']
        if line_number == 1:
            require(kind == 'start' and row['mode'] == mode and row['path'] == trace_path,
                    f'{where} wrong trace start, mode or path')
            continue
        require(type(row['frame']) is int, f'{where} invalid frame')
        if kind in ('event', 'stop'):
            require(row['frame'] == frames, f'{where} {kind} frame mismatch')
            stopped = kind == 'stop'
            if kind == 'event':
                events.append((row['reason'], len(ticks)))
            continue
        frames += 1
        require(kind == 'sample' and row['frame'] == frames and row['mode'] == mode,
                f'{where} expected {mode} sample frame {frames}')
        require(type(row['screen']) is int and row['screen'] == 1 and
                type(row['seed']) is int and row['seed'] == SEED and row['dimension'] == 'home',
                f'{where} wrong world')
        for group in ('render', 'coverage'):
            require((row[group] is None if mode == 'simulate' else isinstance(row[group], dict)),
                    f'{where} inconsistent {group} evidence')
        require(('render_main_cpu_ms' in row['timing']) == (mode == 'render'),
                f'{where} wrong timing mode')
        values = state(row)
        tick = values['simulation.tick']
        reason = row['simulation']['pause_reason']
        steps = row['timing']['simulation_steps']
        require(reason in ('none', 'ecology', 'paused', 'terrain_arrival'),
                f'{where} unexpected pause {reason!r}')
        require(type(steps) is int and steps == int(reason == 'none') and
                tick == len(ticks) + steps, f'{where} discontinuous tick {tick}, steps={steps}')
        if scene == FLIGHT:
            require(abs(values['simulation.elapsed_seconds'] - tick / 60) < 1.e-5,
                    f'{where} simulation clock mismatch')
            if reason == 'paused':
                require(tick in (170, 179, 188), f'{where} unexpected player pause')
        if steps:
            ticks[tick] = values
        else:
            holds[reason] += 1
        waits = row['simulation']['ecology_wait_frames']
        require(type(waits) is int and waits == holds['ecology'],
                f'{where} ecology wait counter {waits}')
    require(stopped and ticks, f'{mode} empty or truncated trace')
    expected = ([('surface-address', t) for t in (170, 179, 188)]
                if scene == FLIGHT else [('look', 35)])
    require(events == expected, f'{mode} events differ from scene {events!r}')
    return frames, ticks, holds


def load(run, mode):
    meta = unique(line.split('=', 1) for line in (run / 'manifest.txt').read_text().splitlines())
    expected = dict(format='voxelcraft-run', ok='true', status='0', failure='',
                    trace_frames='1', capture_count='0', report_count='0', expects_capture='0')
    expected['format.version'] = '2'
    if mode == 'simulate':
        expected.update(window_mode='simulate', backend='none', resolution='none',
                        framebuffer='0x0', renderer='none', render_environment='none')
    else:
        expected.update(window_mode='hidden', backend='wayland', render_environment='hardware')
    for key, value in expected.items():
        require(meta[key] == value, f'{run} manifest {key}={meta[key]!r}, expected {value!r}')
    if mode == 'render':
        require(re.fullmatch(r'[1-9]\d*x[1-9]\d*', meta['framebuffer']) and
                meta['renderer'] not in ('', 'unknown', 'none'), f'{run} missing GPU identity')
    require(meta['binary'] and meta['trace_path'] == meta['run_dir'] + '/trace.jsonl',
            f'{run} manifest lacks a binary or a matching trace path')
    scene = meta['scene']
    require(scene in (FLIGHT, ECOLOGY), f'{run} unsupported scene {scene!r}')
    require((run / 'scene.dsl').read_bytes() == (SCENES / scene).read_bytes(),
            f'{run} scene differs from {scene}')
    log = (run / 'game.log').read_text().splitlines()
    window = ('GAME_WINDOW mode={window_mode} backend={backend} framebuffer={framebuffer} '
              'renderer={renderer}').format(**meta)
    require([l for l in log if l.startswith('GAME_WINDOW ')] == [window],
            f'{run} window and manifest disagree')
    for message in (f'DEBUG_SCRIPT loaded path={meta["run_dir"]}/scene.dsl batch=1',
                    f'DEBUG_TRACE path={meta["trace_path"]}', f'DEBUG_CONTROL start ok seed={SEED}',
                    'DEBUG_SCRIPT exit code=0', 'DEBUG_CONTROL stopped'):
        require(log.count(message) == 1, f'{run} expected one {message}')
    require([l for l in log if l.startswith('DEBUG_SCRIPT exit')] == ['DEBUG_SCRIPT exit code=0']
            and not any(l.startswith('DEBUG_SCRIPT error') or
                        (l.startswith('DEBUG_CONTROL ') and ' error ' in l) for l in log),
            f'{run} script error or duplicate exit')
    commands = [l for l in log if l.startswith('DEBUG_CONTROL ') and
                not l.startswith('DEBUG_CONTROL ready ')]
    with (run / 'trace.jsonl').open() as source:
        frames, ticks, holds = read_trace(source, mode, meta['trace_path'], scene)
    # There are three menu frames before the first playing sample for these DSLs.
    stops = [l for l in log if l.startswith('GAME_SIMULATE stopped')]
    expected_stops = ([f'GAME_SIMULATE stopped frames={frames + 3} ticks={len(ticks)}']
                      if mode == 'simulate' else [])
    require(stops == expected_stops, f'{run} simulation stop disagrees with trace')
    return Replay(meta, commands, ticks, holds, frames)


def check_flight(run):
    ticks = run.ticks
    require(len(ticks) == 428, f'incomplete flight ({len(ticks)} ticks)')
    start = ticks[32]['player.position']
    stop = ticks[164]['player.position']
    require(12.1 < stop[0] - start[0] < 12.35 and 7.4 < stop[2] - start[2] < 7.55 and
            ticks[164]['player.velocity'] == [0, 0, 0], 'walk or braking failed')
    require([ticks[t]['player.input_frames'] for t in range(37, 157)] == list(range(119, -1, -1)),
            'on-foot input skipped or replayed')
    for first, duration in ((211, 90), (325, 93)):
        remaining = [ticks[t]['flight.input_frames'] for t in range(first, first + duration)]
        require(remaining == list(range(duration - 1, -1, -1)), f'ship input diverged at {first}')
    addresses = [line for line in run.commands if line.startswith('DEBUG_CONTROL surface address ')]
    samples = [(178, 54256, 234737, 930), (187, 255978, 227551, 1364), (196, 255953, 227549, 868)]
    require(len(addresses) == len(samples), 'missing terrain sites')
    for line, (tick, u, v, y) in zip(addresses, samples):
        require(f'ok face=0 u={u} v={v} radial={y} ' in line and
                list(map(float, line.split(' position=')[-1].split(','))) == ticks[tick]['player.position'],
                f'terrain site mismatch at tick {tick}')
    blocks = re.findall(r'cell inspect ok address=([\d,]+) known=1 block_id=\d+ block="([^"]+)"',
                        '\n'.join(run.commands))
    require(blocks == [('0,54256,234737,928', 'Tall Grass'), ('0,255978,227551,1362', 'Lichen'),
                       ('0,255953,227549,873', 'Air'), ('0,255955,227546,871', 'Limestone')],
            'wrong river, cliff or vault blocks')
    hits = [t for t, row in ticks.items() if row['flight.contacts'] == 1]
    require(hits and 211 < hits[0] < 300, 'missing hull contact during upward thrust')
    hit = hits[0]
    require(ticks[hit - 1]['player.velocity'][1] > 0 and
            ticks[hit]['flight.input_frames'] > 0 and
            869.17 < ticks[hit]['player.position'][1] < 869.21 and
            1.17 < ticks[hit]['flight.travelled'] < 1.21, 'expected a projecting ledge strike')
    for tick, row in ticks.items():
        require(row['flight.contacts'] == int(tick >= hit) and row['flight.waits'] == 0,
                f'tick {tick} unexpected collision or terrain wait')
        require(not row['flight.inside_solid'], f'tick {tick} clipping')
        if tick >= 208:
            require(row['flight.driving'] and row['flight.travelled'] >= ticks[tick - 1]['flight.travelled'],
                    f'tick {tick} piloting interrupted or clipping')
        if hit <= tick < 325:
            require(row['player.position'] == ticks[hit]['player.position'] and
                    row['flight.speed'] == 0, f'tick {tick} hull drifted through limestone')
    end = ticks[len(ticks)]
    require(end['player.position'][1] < 830 and end['flight.travelled'] > 40 and
            end['flight.fuel'] < ticks[208]['flight.fuel'], 'ship failed to back away')
    return hit


def verify(simulate, render):
    require(__debug__, 'run without -O to enable the ecology verifier')
    cpu = load(simulate, 'simulate')
    gpu = load(render, 'render')
    for name in ('scene', 'binary', 'chunk_workers'):
        require(cpu.manifest.get(name) == gpu.manifest.get(name), f'unmatched {name}')
    require(cpu.manifest['run_dir'] != gpu.manifest['run_dir'], 'same run used twice')
    require(len(cpu.commands) == len(gpu.commands), 'different numbers of control replies')
    for left, right in zip(cpu.commands, gpu.commands):
        require(left == right, f'control reply simulate={left!r} render={right!r}')
    require(len(cpu.ticks) == len(gpu.ticks), 'different numbers of active ticks')
    for tick, row in cpu.ticks.items():
        for name, left in row.items():
            right = gpu.ticks[tick][name]
            if left != right:
                raise ValueError(f'tick {tick} {name} simulate={left!r} render={right!r}')
    scene = cpu.manifest['scene']
    report = dict(scene=scene, ticks=len(cpu.ticks), fields=len(cpu.ticks[1]),
                  simulate_frames=cpu.frames, render_frames=gpu.frames,
                  simulate_holds=cpu.holds, render_holds=gpu.holds,
                  renderer=gpu.manifest['renderer'],
                  scene_sha256=hashlib.sha256((SCENES / scene).read_bytes()).hexdigest())
    if scene == FLIGHT:
        report['contact_tick'] = check_flight(cpu)
    else:
        from test_planet_ecology_return_e2e import verify as check_ecology
        with redirect_stdout(io.StringIO()):
            check_ecology(simulate)
            check_ecology(render)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('simulate', type=Path)
    parser.add_argument('render', type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.simulate, args.render), sort_keys=True))
    except (AssertionError, KeyError, OSError, TypeError, ValueError) as error:
        sys.exit(f'simulation parity failed: {error}')
