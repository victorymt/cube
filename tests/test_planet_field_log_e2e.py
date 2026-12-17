"""Verify a survey, return trip and save round trip in a field log replay.

Run docs/visual/planet-field-log.dsl with scripts/run-scene.sh, then pass
its run directory to this script. The C test covers bearings and capacity.
"""
from pathlib import Path
import re
import sys

from PIL import Image


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log, run
    listings = re.findall(r'DEBUG_CONTROL marker list ok .* count=(\d+) target=(\d+)', log)
    assert listings == [('1', '0'), ('2', '0'), ('2', '0'), ('3', '0'),
                        ('3', '2'), ('2', '0'), ('3', '2'), ('3', '2')], listings
    caves = re.findall(r'DEBUG_CONTROL marker item id=2 (.*)', log)
    assert len(caves) == 6, caves
    assert all('color=cyan' in row and 'name=Lower cave / Y -295 to 115 / lake' in row
               for row in caves), caves
    assert caves[-1] == caves[-2] == caves[-3] and 'target=1' in caves[-1], caves
    shafts = re.findall(r'item id=3 .*color=amber .*name=(Shaft / Y.*)', log)
    assert shafts and shafts[-2] == shafts[-1] + ' / lake', shafts
    frames = sorted((run / 'screenshots').glob('*.png'))
    assert len(frames) == 6, frames
    for index, path in enumerate(frames):
        with Image.open(path) as image:
            assert image.size == (1280, 720), path
            # Check the selected row's bright mint stripe and the same list's
            # disappearance when the final frame enters the marker editor.
            stripe = image.crop((398, 255, 401, 369)).convert('RGB')
            pixels = getattr(stripe, 'get_flattened_data', stripe.getdata)()
            lit = [i // 3 for i, (r, g, b) in enumerate(pixels)
                   if 110 <= r <= 125 and 213 <= g <= 230 and 181 <= b <= 194]
            if index in (0, 5):
                assert not lit, (path, lit)
            else:
                assert len(lit) >= 80, path
                expected = 38 if index == 3 else 0
                assert abs(min(lit) - expected) <= 2, (path, lit)


if __name__ == '__main__':
    verify(Path(sys.argv[1]))
    print('field log replay passed')
