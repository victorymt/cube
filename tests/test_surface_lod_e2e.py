"""Compare frozen Pine Bay silhouettes, edits and ownership with blending disabled."""
from math import dist
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops


SCENES = Path('docs/visual')


def replay(root, name, scene):
    path = root / (name + '.dsl')
    path.write_text(scene)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file', path,
                    '--run-dir', root / name, '--resolution', '1280x720',
                    '--timeout', '360'], check=True)


def captures(root, name, count):
    paths = sorted((root / name / 'screenshots').glob('*.png'))
    assert len(paths) == count, (name, len(paths))
    return paths


def camera(path):
    fields = dict(line.split('=', 1) for line in path.with_suffix('.txt').read_text().splitlines()
                  if '=' in line)
    return tuple(fields[key] for key in ('camera.position', 'camera.target', 'camera.fov_y_degrees'))


def image(path):
    with Image.open(path) as frame:
        assert frame.size == (1280, 720)
        return frame.convert('RGB')


def equal(a, b):
    assert camera(a) == camera(b), (a, b)
    box = ImageChops.difference(image(a), image(b)).getbbox()
    assert box is None, (a, b, box)


def check(root):
    views = captures(root, 'sample', 16)
    assert len({camera(path) for path in views}) == 1
    equal(views[1], views[6])
    assert len({image(views[i]).tobytes() for i in (1, 7, 8, 9)}) == 4
    # Pixel identity is stricter than a two-pixel contour distance. Require
    # nonempty labels and actual merged coverage to reject blank or no-op views.
    for i in (3, 4, 5):
        equal(views[i], views[i+9])
        assert len(image(views[i]).getcolors(65536)) > 10
    levels = {rgb[0]: n for n, rgb in image(views[15]).getcolors()}
    assert set(levels) == {0, 1, 2, 4, 8} and min(levels.values()) > 100
    def coverage(path):
        red, green, blue = image(path).split()
        mask = ImageChops.lighter(red, ImageChops.lighter(green, blue))
        return mask.point(lambda v: 255 if v else 0).tobytes()

    for i in (2, 11, 15):
        assert coverage(views[i]) == coverage(views[3]), views[i]
    bridge = captures(root, 'bridge', 4)
    equal(bridge[1], bridge[3])
    material = image(bridge[1]).getchannel(0)
    assert material.crop((460, 230, 830, 270)).histogram()[7] > 3000  # red deck
    assert material.crop((460, 270, 830, 400)).histogram()[3] > 4000  # stone piers
    assert material.crop((530, 375, 750, 405)).histogram()[21] > 1000  # open channel
    positions = []
    for reference, candidate in zip(captures(root, 'reference', 120),
                                    captures(root, 'candidate', 120)):
        equal(reference, candidate)
        positions.append(tuple(map(float, camera(candidate)[0].split(','))))
    assert dist(positions[0], positions[59]) > 25 and dist(positions[0], positions[-1]) < 2
    print('Pine Bay reference, forced levels, adaptive coverage, bridge and return flight passed', levels)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='pine-bay-lod-'))
    print(directory, flush=True)
    for scene in ('sample', 'bridge'):
        replay(directory, scene, (SCENES / f'pine-bay-lod-{scene}.dsl').read_text())
    flight = (SCENES / 'pine-bay-lod-flight.dsl').read_text()
    for name, mode in [('reference', 'lod-material'), ('candidate', 'lod-adaptive-material')]:
        replay(directory, name, flight.replace('lod-adaptive', mode))
    check(directory)
