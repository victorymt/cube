"""Check the clear skyline and fly through a single cumulus layer above the wooded approach to the ring."""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageStat


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 7, root
    frames = []
    for i, path in enumerate(reports):
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['coverage.cube.local_terrain_ready'] == 'true', path
        if 3 <= i <= 5:
            assert fields['weather.cloud_layer_0_name'] == 'Cumulus', path
            base = float(fields['weather.cloud_reference_y']) + float(fields['weather.cloud_base_height'])
            top = base + float(fields['weather.cloud_thickness'])
            eye = float(fields['camera.position'].split(',')[1])
            assert (eye < base, base < eye < top, eye > top)[i-3], path
        elif i == 6:
            assert fields['weather.name'] == 'Heavy rain', path
        else:
            assert fields['weather.name'] == 'Clear', path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720), path
            frames.append(image.convert('RGB'))

    # Two opposing views of the clear sky, well above the new ridge line.
    # A leftover layer or a solid ribbon across the sky reduces blue contrast.
    for i in (0, 1):
        band = ImageStat.Stat(frames[i].crop((510, 130, 780, 170)))
        assert band.stddev[0] < 2.0 and band.mean[2] - band.mean[0] > 100, reports[i]

    # Preserve bright billows, blue gaps, and the loss of mountain contrast in rain.
    def overhead(i):
        return ImageStat.Stat(frames[i].crop((50, 95, 1200, 332)))

    assert overhead(3).stddev[0] > overhead(2).stddev[0] + 6, 'flat cumulus'
    assert overhead(3).mean[0] > overhead(2).mean[0] + 20, 'missing clouds'
    ridge = (350, 295, 880, 424)
    def contrast(i):
        return ImageStat.Stat(frames[i].crop(ridge).convert('L')).stddev[0]

    assert contrast(6) < contrast(3)*.55, 'missing rain veil'
    assert overhead(6).mean[2] - overhead(6).mean[0] < 55, 'missing rain deck'
    tops = ImageStat.Stat(frames[5].crop((140, 335, 540, 523)))
    assert tops.stddev[0] > 25 and tops.mean[0] > 140, 'missing cloud tops'

    # Horizontal sampling bands make neighbouring scanlines jump in luma.
    inside = frames[4].crop((50, 290, 560, 410)).convert('L')
    rows = [ImageStat.Stat(inside.crop((0, y, inside.width, y+1))).mean[0]
            for y in range(inside.height)]
    assert min(rows) > 150 and max(rows) - min(rows) > 2, 'missing cloud interior'
    assert max(abs(a-b) for a, b in zip(rows, rows[1:])) < 1.2, 'horizontal bands'
    print('Forest cloud flight passed', root)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='forest-cloud-flight-'))
    print(directory, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/pine-bay-cloud-flight.dsl', '--run-dir', directory,
                    '--timeout', '240'], check=True)
    verify(directory)
