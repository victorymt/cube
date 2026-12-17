"""Compare the actual chart images after picking a shaft and a missing layer."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log, run
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 7, reports
    charts = []
    globe = []
    sections = []
    for path in reports:
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['camera.inside_solid'] == 'false', path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            charts.append(image.crop((40, 84, 636, 680)).convert('RGB'))
            globe.append(image.crop((868, 102, 1045, 286)).convert('RGB'))
            sections.append(image.crop((909, 352, 1238, 626)).convert('RGB'))

    def pixels(chart, matches):
        data = getattr(chart, 'get_flattened_data', chart.getdata)()
        return {i for i, pixel in enumerate(data) if matches(*pixel)}

    def shaft(r, g, b):
        return r > 230 and 165 < g < 210 and 48 < b < 99

    def water(r, g, b):
        return b > 100 and g > r * 2 and b > r * 2 and abs(g-b) < 18

    def island(r, g, b):
        return g > 90 and g > r + 20 and g > b + 15

    assert len(pixels(charts[1], island)) > 50000, 'floating rock missing'
    assert len(pixels(charts[3], water)) > 14000, 'underground lake missing'
    assert len(pixels(charts[2], water)) < 300, 'lake showing through upper floor'
    for upper, lower in ((2, 3), (6, 5)):
        a, b = pixels(charts[upper], shaft), pixels(charts[lower], shaft)
        assert len(a) > 900 and a == b, (upper, lower, len(a), len(b))
    # The temporary pin was 240 pixels west and 188 south at the previous zoom.
    pin = charts[4].crop((166, 380, 191, 405))
    assert len(pixels(pin, lambda r, g, b: min(r, g, b) > 235)) > 65, 'pin moved'
    for frame in (1, 2, 3):
        # The translucent panel lets the world change a colour by one level.
        diff = ImageChops.difference(globe[frame], globe[0])
        assert max(high for low, high in diff.getextrema()) <= 1, frame
    # The three selected intervals share one real west-east profile. The
    # dot moves from the top of the island down to each passage floor.
    def dot_rows(section):
        return [y for y in range(section.height)
                if min(section.getpixel((163, y))) > 242]

    anchors = [dot_rows(frame) for frame in sections[1:4]]
    assert all(anchors), anchors
    top, upper, lower = [sum(rows) / len(rows) for rows in anchors]
    assert top < 45 and upper - top > 170 and 20 < lower - upper < 38, anchors
    assert not dot_rows(sections[4]), 'cursor at missing layer'
    assert len(pixels(sections[1], island)) > 2000, 'island profile missing'
    lake = pixels(sections[2], lambda r, g, b: r < 80 and g > 170 and b > 190)
    assert len(lake) > 300, 'lake missing below upper cave'
    rows = [pixel // sections[2].width for pixel in lake if 150 <= pixel % 329 < 160]
    assert rows and lower - 9 < min(rows) < lower and abs(max(rows) - lower) < 3, rows
    assert ImageChops.difference(sections[5], sections[6]).getbbox() is None, 'shaft profile changed'
    print('Map layer picks, section heights, lake, shafts, temporary pin and globe passed', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-map-layers-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-map-layers.dsl', '--run-dir', directory,
                        '--timeout', '600'], check=True)
        verify(directory)
