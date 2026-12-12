#!/usr/bin/env python3
"""Replay fixed cameras in fresh games, keeping every generated DSL and capture."""
import argparse
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
# seed, address (including altitude and orientation), distance, time, weather
HOME = {
    'clear': (1448040515, '0 2092 1700 12 0 -0.35', 8, 0.5, 'clear 0'),
    'forest': (1448040515, '0 1884 1762 12 0 -0.25', 8, 0.5, 'clear 0'),
    'rain': (1448040515, '0 2092 1700 12 0 -0.35', 8, 0.5, 'heavy-rain 0.9'),
    'snow': (1448040515, '0 1884 1762 12 0 -0.25', 8, 0.0, 'snow 0.8'),
    'seam': (1234, '0 3 1032 4 0 -1.1', 12, 0.5, 'clear 0'),
    'corner': (3, '0 19 0 4 0 -1.1', 12, 0.5, 'clear 0'),
    'pole': (36, '2 2048 2048 4 0 -1.1', 12, 0.5, 'clear 0'),
}
SCENES = (*HOME, 'contact', 'planet', 'space')


def scene(name, profile):
    sample = 'stream profile\nwait until perf.report_written timeout 1800' if profile else (
        'let end_frame = debug.frame + 90\nwait until debug.frame >= end_frame timeout 120')
    if name == 'contact':
        return '''terrain varied
world seed 1448040515
start
surface debug planet desert 1234
fly on
view first
world time 0.5
weather force clear 0 36000
teleport 161 94 0 1.570796 -0.25
stream wait 1200
pause on
geology force eruption 1 120
assert geology.position.y == 89
let vent = geology.id
fluid set 184 89 0 255
fluid inspect 184 89 0
assert fluid.inspect_volume == 255
geology step 61
geology stop ${vent}
geology step 1
teleport 185.1 89.01 0.1 0 0
geology inspect
assert geology.cell_contact_credit > 0 && geology.cell_temperature > 373
teleport 185.5 89.7 2.5 0 0
look at 185 89 0.5
pause off
let resume_frame = debug.frame + 2
wait until debug.frame >= resume_frame timeout 10
screenshot
''' + (sample + '\n' if profile else '')
    seed, address, distance, time, weather = HOME.get(name, HOME['clear'])
    setup = f'''terrain varied
world seed {seed}
start
wait until game.screen == "playing" timeout 7200
hud debug off
fly on
view first
view distance {distance}
weather damage off
'''
    if name in ('planet', 'space'):
        setup += '''surface debug planet temperate 1234
assert world.dimension == "planet" && world.surface_topology == "legacy-map"
fly on
landform find river 8192
assert landform.found
let river = landform.position
teleport ${river.x} ${river.y + 14} ${river.z} 0 -0.5
stream wait 1200
world time 0.5
weather force clear 0 36000
'''
        ready = '''wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
'''
        if name == 'space':
            setup += ready + '''screenshot
teleport 0 1000 0 0 0
ship begin
wait until world.dimension == "space" timeout 600
assert world.surface_topology == "none"
'''
        return setup + sample + '\n' + (ready if name == 'planet' else '') + (
            f'assert world.dimension == "{name}"\nscreenshot\n')
    setup += f'''world time {time}
weather force {weather} 36000
surface address {address}
'''
    ready = '''wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1200
'''
    if name in ('forest', 'snow'):
        setup += ready + '''flora near 64
assert flora.near_nearest_taxon == "Scots Pine"
let tree = flora.near_nearest_root
let camera = tree + vec3(-16, 9, 0)
teleport ${camera.x} ${camera.y} ${camera.z} 0 0
look at ${tree.x} ${tree.y + 10} ${tree.z}
'''
    return setup + sample + '\n' + ready + '''assert stream.cube.local_terrain_ready && stream.cube.admitted > 0
assert stream.cube.observation_sequence == render.coverage.observation_sequence
assert render.coverage.admitted == stream.cube.admitted
assert render.coverage.main_solid_draws > 0
screenshot
'''


def check_capture(name, image, last):
    report = dict(line.split('=', 1) for line in image.with_suffix('.txt').read_text().splitlines()
                  if '=' in line)
    dimension = 'home' if name in HOME else 'space' if name == 'space' and last else 'planet'
    expected = {'world.dimension': dimension, 'ui.paused': 'false',
                'render.graphics_quality': 'Medium',
                'coverage.cube.active': 'true' if name in HOME else 'false'}
    if name in HOME:
        expected['weather.phenomenon'] = {'snow': 'Snow', 'rain': 'Heavy rain'}.get(name, 'Clear')
        expected['coverage.cube.local_terrain_ready'] = 'true'
        expected['render.coverage.observation_sequence'] = report['coverage.cube.observation_sequence']
    for field, value in expected.items():
        if report.get(field) != value:
            raise ValueError(f'{image}: expected {field}={value}, got {report.get(field)}')
    subprocess.run([sys.executable, ROOT / 'tests/validate_png.py', image, '1280', '720',
                    '--allow-dark-ui'], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path, help='new artifact directory')
    parser.add_argument('--only', choices=SCENES, action='append')
    parser.add_argument('--profile', action='store_true', help='three independent samples per camera')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/normal/voxelcraft')
    args = parser.parse_args()
    root = args.root.resolve()
    root.mkdir(parents=True)
    failures = []
    for name in args.only or SCENES:
        path = root / f'{name}.dsl'
        path.write_text(scene(name, args.profile))
        for index in range(1, 4 if args.profile else 2):
            run = root / name / f'run{index}'
            try:
                subprocess.run([ROOT / 'scripts/run-scene.sh', '--binary', args.binary.resolve(),
                                '--timeout', '240', '--resolution', '1280x720', '--scene-file', path,
                                '--run-dir', run], cwd=ROOT, check=True)
                images = sorted((run / 'screenshots').glob('*.png'))
                if len(images) != (2 if name == 'space' else 1):
                    raise ValueError('unexpected capture count')
                for image in images:
                    check_capture(name, image, image == images[-1])
                if args.profile and 'sample_frames=600' not in (run / 'scene-perf.keyvalue').read_text().splitlines():
                    raise ValueError('incomplete sample')
            except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as exc:
                print(f'{run}: {exc}', file=sys.stderr)
                failures.append(run)
    if failures:
        sys.exit('Failed runs: ' + ', '.join(map(str, failures)))


if __name__ == '__main__':
    main()
