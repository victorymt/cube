"""Check relief rotation, projected clicks, depth cues and the geology panel."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    clicks = [tuple(round(float(v)) for v in m) for m in re.findall(
        r'DEBUG_CONTROL ui click scheduled x=([.0-9]+) y=([.0-9]+)', log)]
    assert len(clicks) == 4 and clicks[1] == clicks[2], clicks
    button, target, _, pin = clicks
    frames = []
    for path in sorted((run / 'screenshots').glob('*.png')):
        with Image.open(path) as image:
            frames.append(image.convert('RGB'))
    assert len(frames) == 12, len(frames)
    width, height = frames[0].size
    assert (width, height) in ((1280, 720), (640, 480))
    x, y, size = (40, 84, 596) if width == 1280 else (18, 72, 376)
    assert button == (x+size-98, y+25), button
    interior = x+2, y+48, x+size-2, y+size-42
    views = [frame.crop(interior) for frame in frames]

    def changed(first, second, threshold=20):
        diff = ImageChops.difference(views[first], views[second]).convert('L')
        return sum(diff.histogram()[threshold:])

    # The island mesh stays in place when a core temporarily replaces the
    # globe, while orbiting, selecting a layer and toggling lines change it.
    assert not changed(3, 4), 'geology changed the relief geometry'
    for pair in [(0, 1), (1, 2), (1, 3), (3, 5), (5, 6), (7, 8), (9, 10), (1, 11)]:
        assert changed(*pair) > size*size*.012, ('unchanged chart', pair)
    assert changed(8, 9, 8) > size*size*.001, 'missing contour lines'

    def count(frame, point, radius, matches):
        px, py = point
        crop = frame.crop((px-radius, py-radius, px+radius+1, py+radius+1))
        pixels = getattr(crop, 'get_flattened_data', crop.getdata)()
        return sum(matches(*p) for p in pixels)

    # Check the real draw positions independently of the interaction path.
    assert count(frames[2], target, 10, lambda r,g,b: r > 229 and 125 < g < 215 and b < 117) > 18
    assert count(frames[7], pin, 12, lambda r,g,b: min(r,g,b) > 232) > 52
    assert changed(1, 7) < 1200, 'returning to the same chart changed its relief'
    print('Relief rotation, projected target, survey pin and geology passed', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        for path in sys.argv[1:]:
            verify(Path(path))
    else:
        for resolution in ('1280x720', '640x480'):
            directory = Path(tempfile.mkdtemp(prefix='planet-map-relief-'))
            subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                            'docs/visual/planet-map-relief.dsl', '--resolution', resolution,
                            '--run-dir', directory, '--timeout', '600'], check=True)
            verify(directory)
