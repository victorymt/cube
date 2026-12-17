"""Pair lit and untextured views of the same suspended landforms."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat


def verify(run):
    assert 'DEBUG_SCRIPT exit code=0' in (run / 'game.log').read_text()
    frames = sorted((run / 'screenshots').glob('*.txt'))
    assert len(frames) == 10, len(frames)
    cameras = set()
    for a, b in zip(frames[::2], frames[1::2]):
        positions = []
        for frame, mode in ((a, 'final'), (b, 'clay')):
            s = dict(row.split('=', 1) for row in frame.read_text().splitlines() if '=' in row)
            assert s['camera.inside_solid'] == 'false' and s['render.debug_mode'] == mode, frame
            assert int(s['render.coverage.far_patches']) > 0, frame
            for key in ('far_missing', 'live_missing', 'target_missing_sections'):
                assert s['render.coverage.' + key] == '0', (frame, key)
            positions.append(tuple(s['camera.' + k] for k in ('position', 'target', 'fov_y_degrees')))
        assert positions[0] == positions[1], (a, positions)
        cameras.add(positions[0])
        with Image.open(a.with_suffix('.png')) as lit, Image.open(b.with_suffix('.png')) as clay:
            diff = ImageChops.difference(lit.convert('RGB'), clay.convert('RGB'))
            assert max(ImageStat.Stat(diff).mean) > 1, b
    assert len(cameras) == 5
    print('Five fixed views of the archipelago in final and clay rendering')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-archipelago-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-archipelago.dsl', '--run-dir', str(directory)], check=True)
        verify(directory)
