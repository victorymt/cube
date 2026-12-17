"""Check reflections below the Pine Bay waterline, motion and sky response."""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat


def check_shallows(image):
    # Frame six looks down on the ledge, the shallows below it and deeper
    # water to the right. Keep clear of the decorative rock and crosshair.
    shelf = ImageStat.Stat(image.crop((528, 329, 600, 393)))
    shallow = ImageStat.Stat(image.crop((680, 449, 752, 505))).mean
    deep = ImageStat.Stat(image.crop((1080, 449, 1152, 505))).mean
    assert max(shelf.mean) - min(shelf.mean) < 20 and min(shelf.stddev) > 12, 'rock shelf missing'
    assert shelf.mean[0] > shallow[0] + 40, 'rock shelf indistinct from water'
    assert deep[2] > deep[1] + 15, 'open water missing beside shelf'
    assert shallow[1] > shallow[0] + 35 and shallow[1] > deep[1] + 8, 'shallows missing'


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 7, root
    frames = []
    for i, path in enumerate(reports):
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert info['coverage.cube.local_terrain_ready'] == 'true', path
        assert info['environment.underwater'] == 'false', path
        assert info['weather.name'] == ('Heavy rain' if i == 4 else 'Clear'), path
        assert int(info['render.coverage.main_water_draws']) > 0, path
        assert int(info['render.coastal_rock.previews']) == int(i in (1, 2)), path
        if i == 5:
            assert info['camera.inside_solid'] == 'false', path
            assert info['coverage.cube.visual_ready'] == 'true', path
            assert int(info['render.coverage.main_target_lod_missing_sections']) == 0, path
        if i == 0:
            camera = info['camera.position']
        elif i <= 4:
            assert info['camera.position'] == camera, path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720), path
            frames.append(image.convert('RGB'))

    def changed(a, b, box, threshold=15):
        delta = ImageChops.difference(frames[a].crop(box), frames[b].crop(box))
        return sum(delta.convert('L').histogram()[threshold:])

    # The preview ends at y=403. Compare consecutive frames on insertion
    # and removal, well below its base and away from the crosshair.
    rock = (566, 263, 712, 355)
    reflection = (565, 417, 710, 480)
    open_water = (280, 417, 425, 480)
    for a, b in ((0, 1), (2, 3)):
        assert changed(a, b, rock) > 7000, 'preview missing'
        assert changed(a, b, reflection) > 1500, 'reflection missing'
        assert changed(a, b, open_water) < 300, 'unrelated water changed'

    # After 48 frames the reflection should move while the rock stays put.
    assert changed(1, 2, reflection, 10) > 300, 'static reflection'
    assert changed(1, 2, rock, 10) < 500, 'rock moved'
    clear, rain = [ImageStat.Stat(frames[i].crop(open_water)).mean for i in (3, 4)]
    assert rain[2] < clear[2] - 20, 'rain did not darken the sea'
    red, _, blue = ImageStat.Stat(frames[6].crop(open_water)).mean
    assert red > blue + 10, 'sunset tint missing'
    check_shallows(frames[5])
    print('Pine Bay water replay passed', root)


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='pine-bay-water-'))
    print(root, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                    'docs/visual/pine-bay-water.dsl', '--run-dir', root, '--timeout', '240'],
                   check=True)
    verify(root)
