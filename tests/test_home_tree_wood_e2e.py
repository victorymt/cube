"""Check the Pine Bay cut, distant coverage, return and save in real frames."""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageStat


def bark(path, y):
    # A band below the crosshair sees grass through the cut. The upper trunk
    # must disappear and only the lower stump should retain reddish bark.
    with Image.open(path) as image:
        assert image.size == (1280, 720)
        red, green = ImageStat.Stat(image.crop((628, y, 652, y + 18))).mean[:2]
        return red - green


def check(root):
    frames = sorted((root / 'screenshots').glob('*.png'))
    assert len(frames) == 8, frames
    assert min(bark(frames[0], 394), bark(frames[0], 260)) > 15
    for path in (frames[1], frames[6], frames[7]):
        assert bark(path, 394) < -10, path
        assert bark(path, 260) < 10 and bark(path, 450) > 15, path
    for path in frames[2:6]:
        report = dict(line.split('=', 1) for line in path.with_suffix('.txt').read_text().splitlines()
                      if '=' in line)
        for key in ('live_missing', 'live_duplicates', 'far_missing'):
            assert report['render.coverage.' + key] == '0', (path, key)
        if path == frames[5]:
            assert int(report['render.coverage.far_edited']) > 0, path


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='cube-pine-bay-tree-'))
    print(root, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/pine-bay-tree.dsl', '--run-dir', root, '--force'], check=True)
    check(root)
    print('Pine Bay wood, flight and reload passed', root)
