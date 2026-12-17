"""Prove the offline parity checker rejects damaged copies of real evidence."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from test_simulation_parity import FLIGHT, require, verify


def check(simulate, render):
    valid = verify(simulate, render)
    checker = Path(__file__).with_name('test_simulation_parity.py')
    controls = []
    with tempfile.TemporaryDirectory(prefix='simulation-controls-') as tmp:
        cpu, gpu = Path(tmp) / 'cpu', Path(tmp) / 'gpu'
        pairs = [(simulate, cpu), (render, gpu)]
        for original, copy in pairs:
            copy.mkdir()
            for name in ('scene.dsl', 'trace.jsonl', 'manifest.txt', 'game.log'):
                shutil.copyfile(original / name, copy / name)

        def reject(label, expected, paths=None):
            result = subprocess.run([sys.executable, '-B', checker, *(paths or (cpu, gpu))],
                                    text=True, capture_output=True)
            require(result.returncode == 1 and 'simulation parity failed:' in result.stderr and
                    expected in result.stderr, f'{label}: unexpected result {result!r}')
            controls.append(label)
            for original, copy in pairs:
                shutil.copyfile(original / 'trace.jsonl', copy / 'trace.jsonl')

        def mutate(copy, operation, tick=1):
            path = copy / 'trace.jsonl'
            lines = path.read_text().splitlines()
            for i, line in enumerate(lines):
                row = json.loads(line)
                if (row['type'] == 'sample' and row['timing']['simulation_steps'] == 1 and
                        row['simulation']['tick'] == tick):
                    operation(row)
                    lines[i] = json.dumps(row)
                    path.write_text('\n'.join(lines) + '\n')
                    return
            raise ValueError(f'no sample at tick {tick}')

        reject('same process twice', 'manifest window_mode', (cpu, cpu))
        trace = gpu / 'trace.jsonl'
        lines = trace.read_text().splitlines()
        trace.write_text('\n'.join(lines[:-1]) + '\n')
        reject('missing stop', 'truncated')
        trace.write_text('\n'.join([lines[0], *lines[2:]]) + '\n')
        reject('missing frame', 'frame')
        trace.write_text('\n'.join(['{"version":1,' + lines[0][1:], *lines[1:]]) + '\n')
        reject('duplicate JSON key', 'duplicate key')
        mutate(cpu, lambda row: row['simulation'].update(tick=1), tick=2)
        reject('duplicate tick', 'discontinuous tick')
        mutate(cpu, lambda row: row['player'].update(yaw=float('nan')))
        reject('non-finite', 'non-finite')
        mutate(cpu, lambda row: row['flight'].update(contacts=False))
        reject('boolean count', 'bad flight.contacts')
        mutate(gpu, lambda row: row['player']['position'].__setitem__(2, 123.25))
        reject('single-tick displacement', 'tick 1 player.position')
        mutate(cpu, lambda row: row.update(render={}))
        reject('render data in simulation', 'inconsistent render')
        for _, copy in pairs:
            mutate(copy, lambda row: row['flight'].pop('fuel'))
        reject('missing in both', 'fuel')
        if valid['scene'] == FLIGHT:
            for _, copy in pairs:
                path = copy / 'trace.jsonl'
                rows = [json.loads(line) for line in path.read_text().splitlines()]
                for row in rows:
                    if row['type'] == 'sample':
                        row['flight']['contacts'] = 0
                path.write_text(''.join(json.dumps(row) + '\n' for row in rows))
            reject('no actual strike in either trace', 'missing hull contact')
        else:
            mutate(gpu, lambda row: row['simulation'].update(post_motion_pending_steps=1))
            reject('false ecological transition', 'simulation.post_motion_pending_steps')
        for _, copy in pairs:
            with (copy / 'scene.dsl').open('a') as file:
                file.write('# unexpected scene change\n')
        reject('changed scene in both', 'scene differs')
    return dict(scene=valid['scene'], rejected=controls)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('simulate', type=Path)
    parser.add_argument('render', type=Path)
    args = parser.parse_args()
    print(json.dumps(check(args.simulate, args.render)))
