"""Check chart orientation, a real pier waypoint, globe clicks and a reload."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops


def pixels_near(frame, x, y, matches):
    return sum(matches(*frame.getpixel((u, v)))
               for u in range(x - 8, x + 9) for v in range(y - 8, y + 9))


def amber(r, g, b):
    return r > 208 and 129 < g < 219 and b < 123


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert re.findall(r'marker list ok dimension=home surface=0 count=1 target=(\d+)',
                      log) == ['1', '0', '1', '1']
    assert re.findall(r'map zoom level=(\d+)', log) == ['7', '9', '10', '2', '9']
    assert log.count('DEBUG_CONTROL ui click scheduled') == 2
    assert 'DEBUG_CONTROL load result=Loaded' in log
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 9, run
    frames = []
    for path in reports:
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['world.dimension'] == 'home' and fields['camera.inside_solid'] == 'false'
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            frames.append(image.convert('RGB'))
    for i in [0, 8]:
        assert pixels_near(frames[i], 600, 88, amber) > 60, 'missing HUD arrow'
    for i in [1, 2, 3, 4, 7]:
        assert pixels_near(frames[i], 338, 382, lambda *rgb: min(rgb) > 240) > 40
        assert pixels_near(frames[i], 963, 181, amber) >= 30, 'globe pin must be NE'
    # The chart is 596 pixels across. Halving the scale halves the offset
    # between the clearing and the pier. The pin head is 4 px above its tip.
    for i, span in [(3, 65536), (4, 131072), (7, 65536)]:
        x = round(338 + (336623.0625 - 310332) * 596 / span)
        y = round(382 - (183695.8125 - 166402) * 596 / span) - 4
        assert pixels_near(frames[i], x, y, amber) >= 35, i
    for i in [5, 6]:
        assert pixels_near(frames[i], 338, 378, amber) >= 35, 'focus on pier'
        assert pixels_near(frames[i], 954, 195, amber) >= 20, 'globe recentered'
    for rect in [(565, 207, 588, 237), (935, 161, 992, 210)]:
        diff = ImageChops.difference(frames[3].crop(rect), frames[7].crop(rect))
        assert diff.getbbox() is None, 'waypoint moved after reload'
    print('Regional map, globe picks, HUD direction and reload passed', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-map-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-map.dsl', '--run-dir', directory,
                        '--timeout', '360'], check=True)
        verify(directory)
