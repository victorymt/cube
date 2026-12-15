"""Fly across the Pine Bay tree line and catch single-frame LOD changes."""
from math import dist
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageFilter


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 72, root
    positions, changes = [], []
    # Three clumps which used to change from narrow proxies to full crowns
    # in one frame. Also check the distant island and the lake where the
    # last local chunks arrive. Birds sometimes cross the ridge to the left.
    boxes = [(540, 341, 610, 396), (303, 350, 378, 393), (450, 326, 563, 363),
             (566, 195, 690, 231), (620, 275, 764, 312)]
    last = None
    for path in reports:
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        positions.append(tuple(map(float, info['camera.position'].split(','))))
        changes.append(int(info['chunks.lod_target_changes']))
        assert int(info['render.coverage.main_flora_draws']) > 0, path
        with Image.open(path.with_suffix('.png')) as frame:
            assert frame.size == (960, 540)
            current = frame.convert('L').filter(ImageFilter.BoxBlur(2))
        if last is not None:
            # Suppress individual texels and retain abrupt changes over a
            # crown or headland. The old flight peaks at 52–58 for crowns
            # and 45 for the island when the horizon rings move.
            delta = ImageChops.difference(current, last).filter(ImageFilter.BoxBlur(3))
            for box in boxes:
                peak = delta.crop(box).getextrema()[1]
                assert peak < 38, (path, box, peak)
        last = current
    assert dist(positions[0], positions[-1]) > 35 and changes[-1] > changes[0]
    print('Pine Bay LOD handoff passed', root)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='pine-bay-handoff-'))
    print(directory, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/pine-bay-handoff.dsl', '--run-dir', directory,
                    '--resolution', '960x540', '--timeout', '240'], check=True)
    verify(directory)
