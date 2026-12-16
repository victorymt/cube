"""Check the Pine Bay skyline beyond the old 512-block sampling grid."""
from math import dist
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 8, root
    frames, positions = [], []
    for i, path in enumerate(reports):
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert info['render.coverage.far_pending'] == info['render.coverage.live_pending'] == '0', path
        assert info['coverage.cube.local_terrain_ready'] == 'true', path
        assert info['render.coverage.main_target_lod_missing_sections'] == '0', path
        assert info['weather.name'] == ('Heavy rain' if i == 4 else 'Clear'), path
        chunks = int(info['render.distance_chunks'])
        assert chunks == 12 if i < 6 else 1 <= chunks <= 3, path
        assert int(info['render.coverage.far_draws']) > 0 and info['render.coverage.far_missing'] == '0', path
        positions.append(tuple(map(float, info['camera.position'].split(','))))
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720), path
            frames.append(image.convert('RGB'))

    assert positions[1] == positions[2] == positions[6]
    assert positions[3] == positions[4]
    assert dist(positions[6], positions[7]) > 16, 'did not cross a grid step'

    def blue(i, box):
        return ImageStat.Stat(frames[i].crop(box)).mean[2]

    # With the old terrain grid and the new clear-air fog, both of these
    # patches show sky. The far shore must rise above the crosshair.
    for i in (2, 6, 7):
        sky = blue(i, (570, 260, 660, 290))
        ridge = blue(i, (580, 338, 680, 352))
        sea = blue(i, (270, 415, 360, 459))
        assert sky - ridge > 18 and ridge - sea > 6, (reports[i], sky, ridge, sea)

        # Ocean reflection fades towards the camera. A second bright stripe
        # below the skyline means back-facing ocean overwrote the near shell.
        ocean = frames[i].getchannel('R').crop((0, 350, 400, 550))
        increase = ImageChops.subtract(ocean.crop((0, 6, 400, 200)), ocean.crop((0, 0, 400, 194)))
        assert sum(increase.histogram()[13:]) == 0, reports[i]

    # Look inland, then along the cube edge. The ridge must stay distinct
    # from the sky even when the camera is above the scattered clouds.
    for i in (1, 5):
        sky = blue(i, (570, 260, 660, 290))
        assert sky - blue(i, (440, 345, 540, 370)) > 30, reports[i]
    # The old smooth shell preserved the skyline but erased both the
    # stepped rock faces on the left and the beach on the right.
    slope = frames[1].crop((40, 370, 310, 460)).convert('L')
    rows = ImageChops.difference(slope.crop((0, 1, 270, 90)), slope.crop((0, 0, 270, 89)))
    assert sum(rows.histogram()[10:]) > 1000, 'missing rock terraces'
    # The far bank lies beyond the streamed chunks. Plain grass alone
    # leaves this region without the dark greens of the canopy.
    crowns = frames[1].crop((585, 350, 730, 390))
    canopy = (crowns.getpixel((x, y)) for y in range(crowns.height) for x in range(crowns.width))
    assert sum(g > r + 17 and g > b + 3 and r < 130 for r, g, b in canopy) > 250, 'missing far woodland'
    # The far bank has a grass cap. Sand is on the right-hand spit and
    # takes on the same cool skylight as the nearby terrain.
    bank = frames[1].crop((580, 392, 689, 426))
    pixels = [bank.getpixel((x, y)) for y in range(bank.height) for x in range(bank.width)]
    assert sum(g > r+25 and g > b+10 for r, g, b in pixels) > 200, 'missing grassy bank'
    assert sum(b > r+60 for r, g, b in pixels) > 600, 'missing bay'
    # Straddle the dry spit and its channel below the grey rock at the tip.
    beach = frames[1].crop((985, 510, 1140, 615))
    pixels = [beach.getpixel((x, y)) for y in range(beach.height) for x in range(beach.width)]
    assert sum(r > 180 and r > b+6 and g > b+12 for r, g, b in pixels) > 2500, 'missing sand'
    assert sum(b > r+60 for r, g, b in pixels) > 3000, 'missing water beside sand'

    channel = (270, 415, 360, 459)
    assert blue(3, channel) > blue(4, channel) + 20, 'missing storm response'
    print('Pine Bay distant terrain replay passed', root)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='pine-bay-distance-'))
    print(directory, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/pine-bay-distance.dsl', '--run-dir', directory,
                    '--timeout', '240'], check=True)
    verify(directory)
