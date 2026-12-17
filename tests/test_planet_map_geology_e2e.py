"""Compare visible core depths and material plots to the chart replay."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def verify(run):
    assert 'DEBUG_SCRIPT exit code=0' in (run / 'game.log').read_text()
    images = []
    for path in sorted((run / 'screenshots').glob('*.png')):
        with Image.open(path) as image:
            assert image.size == (1280, 720)
            images.append(image.convert('RGB'))
    assert len(images) == 8, len(images)

    def cursor(frame):
        # The orange depth mark spans the rock strip and the hardness plot.
        def amber(x, y):
            r, g, b = images[frame].getpixel((x, y))
            return r > 240 and 180 < g < 210 and b < 115
        return [x for x in range(676, 1232)
                if all(amber(x, y) for y in (318, 363, 436))]

    for frame, depth in [(1, 0), (2, 8), (3, 8), (4, 0), (5, 0), (7, 0)]:
        center = 676 + int(556 * (depth + .5) / 65)
        assert center in cursor(frame), (frame, cursor(frame))
    assert not cursor(6), 'core still drawn where the cave floor is absent'
    # Changing depth must leave the natural site and the other sampled bands alone.
    for region in ((672, 92, 1234, 250), (770, 305, 1228, 452)):
        diff = ImageChops.difference(images[1].crop(region), images[2].crop(region))
        assert not diff.getbbox(), (region, diff.getbbox())

    # A homogeneous island of stone has a flat 72% hardness line. The first
    # river sample is a softer, 28% pebble bed at the left end of the plot.
    def line(frame, x):
        return [y for y in range(350, 452)
                if images[frame].getpixel((x, y)) == (120, 230, 193)]

    for frame, x, hardness in ((3, 920, .72), (3, 1100, .72), (7, 683, .28)):
        cap = 454 - round(103 * hardness) - 2
        assert cap in line(frame, x), (frame, x, line(frame, x))
    print('Geology sidebar, interactive core and material graphs passed', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-map-geology-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-map-geology.dsl', '--run-dir', directory,
                        '--timeout', '600'], check=True)
        verify(directory)
