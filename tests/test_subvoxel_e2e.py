"""Check projected samples, apertures, cast shadows and removal at two seam sites.

Run after building voxelcraft. The gallery only exercises surface rendering.
Player collision and terrain edits belong to the next stage.
"""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat


def mean(image, box):
    return ImageStat.Stat(image.crop(box).convert('L')).mean[0]


def verify(root):
    files = sorted((root / 'screenshots').glob('*.png'))
    assert len(files) == 12
    frames, info = [], []
    for file in files:
        report = dict(line.split('=', 1) for line in file.with_suffix('.txt').read_text().splitlines()
                      if '=' in line)
        assert report['coverage.cube.local_terrain_ready'] == 'true', file
        assert report['camera.inside_solid'] == 'false', file
        with Image.open(file) as frame:
            assert frame.size == (1280, 720)
            frames.append(frame.convert('RGB'))
        info.append(report)
    for a, b in [(1, 2), (6, 7), (10, 11)]:
        for key in ('camera.position', 'camera.target'):
            assert info[a][key] == info[b][key], (a, b, key)

    # Compare albedo to the same background. The hole in the rock faces water,
    # so allow small changes between frames. The window faces static snow.
    assert info[1]['render.debug_mode'] == info[2]['render.debug_mode'] == 'albedo'
    delta = ImageChops.difference(frames[1], frames[2])
    for x in (390, 668, 890):
        assert mean(delta, (x, 401, x+12, 416)) < 12, ('gap', x)
    for x in (320, 490, 710, 815, 955):
        assert mean(delta, (x, 401, x+12, 416)) > 22, ('solid', x)
    # Width at chest height separates the two trunks at the same distance.
    row = delta.convert('L').crop((0, 409, 1280, 410))
    birch = sum(row.crop((305, 0, 375, 1)).histogram()[20:])
    oak = sum(row.crop((417, 0, 545, 1)).histogram()[20:])
    assert 24 < birch < 60 and oak > 1.6*birch, (birch, oak)

    # Light through the window must reach the plinth inside its darker frame.
    assert info[7]['render.debug_mode'] == 'shadow'
    assert mean(frames[7], (610, 404, 690, 434)) > 215
    for box in [(533, 400, 560, 430), (734, 398, 755, 430), (600, 466, 690, 480)]:
        assert mean(frames[7], box) < 135, box
    # The face-edge replay looks back across the water. Removing the gallery
    # restores the hillside and leaves the sky unchanged.
    back = ImageChops.difference(frames[10], frames[11])
    assert mean(back, (325, 302, 363, 457)) > 28
    assert mean(back, (180, 95, 330, 132)) < 8


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='cube-subvoxel-'))
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/subvoxel-gallery.dsl', '--run-dir', root], check=True)
    verify(root)
    print('Subvoxel gallery passed', root)
