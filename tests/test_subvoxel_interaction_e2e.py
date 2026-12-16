"""Play the Homeworld interaction route and check its save in a fresh process."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from PIL import Image, ImageStat


def run(root, scene):
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    f'docs/visual/subvoxel-{scene}.dsl', '--run-dir', root, '--force'], check=True)
    return (root / 'game.log').read_text()


def check_cut(root):
    # The middle opens to sky. Bark must still cover both adjacent bands.
    def blue(path, y):
        with Image.open(path) as image:
            return ImageStat.Stat(image.crop((610, y, 632, y + 12))).mean[2]

    original = sorted((root / 'save' / 'screenshots').glob('*.png'))
    restored = sorted((root / 'load' / 'screenshots').glob('*.png'))
    assert len(original) == 4 and len(restored) == 2
    assert blue(original[2], 325) < 85
    for path in (original[3], restored[0]):
        assert blue(path, 325) > 125, path
        assert max(blue(path, 278), blue(path, 480)) < 85, path


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='cube-subvoxel-play-'))
    print(root, flush=True)
    log = run(root / 'save', 'interaction')
    assert 'mouse right subvoxel removed=1 owner=4' in log
    assert 'mouse left subvoxel removed=738 owner=2' in log
    assert 'subvoxel carve ok removed=512' in log
    save = root / 'save' / 'voxelcraft_save.txt'
    assert save.read_bytes().startswith(b'VOXELCRAFT_SAVE_V32')
    (root / 'load').mkdir()
    shutil.copy(save, root / 'load')
    run(root / 'load', 'reload')
    check_cut(root)
    print('Subvoxel interaction and fresh reload passed', root)
