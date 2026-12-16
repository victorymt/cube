"""Replay a generated Homeworld lake from the water, both banks, summit and ship.

Check the silhouettes at two view distances, cloud occlusion in rain and actual
landings. The bare-ground route is checked separately by test_terrain_cube.
"""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageStat


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 10, root
    frames, heights, cameras = [], [], []
    for i, path in enumerate(reports):
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert info['world.seed'] == '1448040515' and info['world.dimension'] == 'home', path
        assert info['camera.inside_solid'] == info['environment.underwater'] == 'false', path
        assert info['coverage.cube.local_terrain_ready'] == 'true', path
        for field in ('live_pending', 'live_missing', 'far_pending', 'far_missing',
                      'main_target_lod_missing_sections'):
            assert info['render.coverage.' + field] == '0', (path, field)
        assert int(info['render.coverage.far_draws']) > 0, path
        assert int(info['render.coverage.main_water_triangles']) > 0, path
        assert info['weather.name'] == ('Heavy rain' if i in (2, 3) else 'Clear'), path
        distance = int(info['render.distance_chunks'])
        assert (1 <= distance < 12 if i == 4 else distance == 12), path
        cameras.append((info['camera.position'], info['camera.target']))
        heights.append(float(info['player.position'].split(',')[1]))
        if i in (5, 6, 7):
            assert info['player.on_ground'] == 'true' and info['player.floating'] == 'false', path
            assert abs(heights[i] - (164, 159, 238)[i - 5]) < .1, path
        if i in (2, 3):
            base = float(info['weather.cloud_reference_y']) + float(info['weather.cloud_base_height'])
            eye = float(info['camera.position'].split(',')[1])
            top = base + float(info['weather.cloud_thickness'])
            assert (base < eye < top if i == 2 else eye > top), path
        assert (info['player.driving'] == 'true') == (i == 9), path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720), path
            frames.append(image.convert('RGB'))

    assert cameras[0] == cameras[1] == cameras[2] == cameras[4], 'lake camera moved'
    assert heights[8] > heights[7] and heights[9] > 215, 'overlook or ship climb missing'

    def mean(i, box):
        return ImageStat.Stat(frames[i].crop(box)).mean

    # The open pass separates the subsidiary peak on the left from the
    # prominent crest on the right. The original skyline was sky at both.
    peak = (699, 187, 739, 208)
    rock = (697, 231, 744, 264)
    gap = (520, 222, 560, 286)
    for i in (0, 4):
        sky = mean(i, gap)[2]
        assert sky - mean(i, (412, 295, 442, 318))[2] > 30, (reports[i], 'left peak')
        assert sky - mean(i, peak)[2] > 30, (reports[i], 'main peak')
        assert mean(i, peak)[0] - mean(i, rock)[0] > 20, (reports[i], 'snow over rock')
        red, _, blue = mean(i, (552, 494, 733, 568))
        assert blue - red > 50, (reports[i], 'blue lake')

    trees = frames[0].crop((218, 300, 834, 458))
    pixels = (trees.getpixel((x, y)) for y in range(trees.height) for x in range(trees.width))
    assert sum(r < 125 and g > r + 16 and g > b + 3 for r, g, b in pixels) > 8000, 'forest'
    assert min(mean(7, (611, 502, 792, 578))) > 175, 'summit snow'
    assert mean(0, peak)[0] - mean(1, peak)[0] > 10, 'morning light'
    assert mean(0, gap)[2] - mean(2, gap)[2] > 30, 'rain clouds'

    # Inside a rain cloud the bottom of its bounding box used to paint
    # a bright grey cutout over the deep part of the near lake.
    near = mean(2, (560, 575, 730, 615))
    middle = mean(2, (520, 480, 740, 526))
    assert near[0] < middle[0] + 20, (reports[2], 'cloud cuts through lake', near, middle)
    assert near[2] - near[0] > 35, (reports[2], 'lake obscured by cloud', near)
    assert mean(2, gap)[0] - mean(2, (617, 306, 665, 352))[0] > 25, 'lost near treetops'
    assert mean(3, (500, 393, 568, 452))[0] - mean(3, (622, 345, 677, 382))[0] > 15, 'crest obscured'
    print('Snowpeak Lake replay passed', root)


if __name__ == '__main__':
    directory = Path(tempfile.mkdtemp(prefix='snowpeak-lake-'))
    print(directory, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/snowpeak-lake.dsl', '--run-dir', directory,
                    '--timeout', '360'], check=True)
    verify(directory)
