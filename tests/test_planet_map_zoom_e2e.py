"""Exercise wheel input, contour overlays and a four-layer survey pin."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert log.count('DEBUG_CONTROL ui wheel scheduled') == 2
    frames = []
    for path in sorted((run / 'screenshots').glob('*.png')):
        with Image.open(path) as shot:
            assert shot.size == (1280, 720)
            frames.append(shot.convert('RGB'))
    assert len(frames) == 9
    # Only chart relief and the legend should change on toggling contours.
    # Ignore the HUD at the top and bottom. A visible line darkens the land.
    interior = (42, 130, 634, 635)
    diff = ImageChops.subtract(frames[1].crop(interior), frames[0].crop(interior))
    assert sum(diff.convert('L').histogram()[12:]) > 500, 'no visible isolines'
    # The cursor was a quarter of a chart from the west and south edges. Its
    # white survey ring should not move as scale, center and stratum change.
    for index, frame in enumerate(frames):
        ring = frame.crop((177, 519, 201, 543))
        values = getattr(ring, 'get_flattened_data', ring.getdata)()
        assert sum(min(pixel) > 235 for pixel in values) > 65, ('pin moved', index)
    # The white player arrow moves up and east from the chart center while
    # zooming in. A centered zoom would leave it at (338, 382).
    for index, x, y in [(0, 338, 382), (3, 400, 320), (8, 338, 382)]:
        arrow = frames[index].crop((x-10, y-10, x+10, y+10))
        values = getattr(arrow, 'get_flattened_data', arrow.getdata)()
        assert sum(min(pixel) > 235 for pixel in values) > 38, ('arrow moved', index)
    print('Chart zoom, contour toggle and fixed survey pin passed', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-map-zoom-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-map-zoom.dsl', '--run-dir', directory,
                        '--timeout', '600'], check=True)
        verify(directory)
