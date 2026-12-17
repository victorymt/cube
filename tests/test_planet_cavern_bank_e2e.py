"""Check the eleven captures from planet-cavern-bank.dsl on varied Homeworld.

The colour test is specific to the fixed clear sky, camera angles and 16:9
framing of this replay. It detects bright sky-coloured leaks, including gaps
in a complete set of meshes. It cannot diagnose the source of a gap or
identify missing terrain that exposes a dark background. The ascent and
outdoor views deliberately include sky and are excluded from that test.
"""
from math import dist
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image


LOOKS = {2: (-1.17, -1.35), 3: (-1.17, -.39), 8: (-1.84, .13)}


def sky_pixels(path, shot):
    with Image.open(path) as png:
        image = png.convert('RGB')
    w, h = image.size
    assert w * 9 == h * 16, (path, image.size)
    if shot == 8:
        # Inspect the ceiling to the right of the rock pillar. Water shines
        # through the pillar itself and the lower half includes the lake.
        image = image.crop((w // 2, 0, w, h // 2))
    data = getattr(image, 'get_flattened_data', None) or image.getdata
    return sum(b > 192 and b - r > 25 and g - r > 10 and b - g > 12
               for r, g, b in data()), w * h


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log, run
    frames = sorted((run / 'screenshots').glob('*.txt'))
    assert len(frames) == 11, frames
    poses = []
    gaps = []
    for shot, frame in enumerate(frames, 1):
        fields = dict(line.split('=', 1) for line in frame.read_text().splitlines() if '=' in line)
        image = frame.with_suffix('.png')
        assert image.is_file(), image
        assert fields['world.seed'] == '1448040515' and fields['world.dimension'] == 'home', frame
        assert fields['render.debug_mode'] == 'final' and fields['camera.third_person'] == 'false', frame
        assert int(fields['render.coverage.far_patches']) > 0, frame
        poses.append(tuple(map(float, fields['player.position'].split(','))))
        assert fields['camera.inside_solid'] == fields['environment.underwater'] == 'false', frame
        assert fields['ship.waits'] == '0', frame
        assert int(fields['ship.contacts']) == int(4 <= shot <= 9), frame
        assert (fields['player.driving'] == 'true') == (shot in (2, 3, 4, 10, 11)), frame
        for name in ('far_missing', 'live_missing', 'live_duplicates'):
            assert fields['render.coverage.' + name] == '0', (frame, name)
        if 4 <= shot <= 9:
            assert fields['player.on_ground'] == 'true', frame
            assert fields['environment.feet_submerged'] == 'false', frame
            assert abs(poses[-1][1] - poses[3][1]) < .1, frame
        if shot in LOOKS:
            assert fields['weather.phenomenon'] == 'Clear' and float(fields['world.daylight']) > .95, frame
            look = float(fields['player.yaw_radians']), float(fields['player.pitch_radians'])
            assert dist(look, LOOKS[shot]) < .01, (frame, look)
            count, area = sky_pixels(image, shot)
            # Tolerate scattered bright fragments up to 0.01% of the frame.
            limit = area // 10000
            print(f'Capture {shot}   sky-coloured pixels {count}   limit {limit}')
            if count > limit:
                gaps.append((frame.name, count))
    assert poses[0][1] - poses[3][1] > 550 and poses[10][1] - poses[3][1] > 550, poses
    assert dist(poses[3], poses[5]) > 24 and dist(poses[3], poses[8]) < 4.3, poses
    assert dist(poses[0][::2], poses[10][::2]) < .1, poses
    assert not gaps, ('possible sky leaks inside the cavern', gaps)
    print('Returned through the same shaft after walking the dry lake shore', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        root = Path(tempfile.mkdtemp(prefix='planet-cavern-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-cavern-bank.dsl', '--run-dir', str(root / 'bank'),
                        '--timeout', '420'],
                       env=dict(os.environ, XDG_CACHE_HOME=str(root)), check=True)
        verify(root / 'bank')
