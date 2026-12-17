"""Preview one production ring support, its hall, walkway and handrail."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat


MODULES = {
    'support': 'Bearing forks',
    'interior': 'Crossbeams and pier lights',
    'walkway': 'Marked approach',
    'detail': 'Brass handrail and amber inlay',
}


def check_image(path, mode):
    with Image.open(path) as image:
        rgb = image.convert('RGB')
    r, g, b = rgb.split()
    if mode == 'clay':
        assert not ImageChops.difference(r, g).getbbox(), path
        assert not ImageChops.difference(r, b).getbbox(), path
    else:
        assert ImageStat.Stat(ImageChops.difference(r, b)).mean[0] > 1, path
    # A view centred on an unbroken wall can still submit every monument layer.
    w, h = rgb.size
    centre = rgb.crop((w // 4, h // 4, 3 * w // 4, 3 * h // 4))
    assert ImageStat.Stat(centre.convert('L')).stddev[0] > 3, path
    return rgb.resize((512, 288), Image.Resampling.LANCZOS)


def check_features(module, colour, clay):
    # Use the 512 by 288 previews and broad regions to allow minor lighting
    # variations. The live counters include submitted parts behind the camera.
    def amber(box):
        return sum(n for n, (r, g, b) in colour.crop(box).getcolors(512 * 288)
                   if r > 158 and r > g + 30 and g > b + 32)

    if module == 'support':
        # The pylon rises between the ring opening and the sky outside it.
        def light(box):
            return ImageStat.Stat(clay.crop(box)).mean[0]
        pylon = light((202, 92, 280, 175))
        assert min(light((128, 21, 177, 77)), light((342, 78, 425, 128))) > pylon + 50, module
    elif module == 'interior':
        for box in ((6, 122, 220, 183), (302, 122, 506, 183)):
            lights = sum(n for n, (r, g, b) in colour.crop(box).getcolors(512 * 288)
                         if g > 124 and b > 110 and g > r + 32)
            assert lights > 60, (module, box)
    elif module == 'walkway':
        for box in ((0, 146, 205, 177), (308, 146, 512, 177)):
            assert amber(box) > 10, (module, box)
    elif module == 'detail':
        assert amber((219, 136, 289, 168)) > 30, module


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and 'DEBUG_CONTROL hud visible=0' in log, run
    sites = re.findall(r'surface monument ok kind=ring ordinal=0 key=(\d+)', log)
    assert len(sites) == len(MODULES) and len(set(sites)) == 1, sites
    captures = []
    for path in (run / 'screenshots').glob('*.txt'):
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        captures.append((int(fields['capture.id']), path, fields))
    captures.sort()
    assert len({capture for capture, _, _ in captures}) == len(captures), run
    assert len(captures) == len(MODULES) * 2, (run, len(captures))

    sheet = Image.new('RGB', (1056, 64 + 332 * len(MODULES)), '#121820')
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default(size=18)
    draw.text((12, 12), f'RING 0     /     Site {sites[0]}     /     Seed 1448040515', '#96dfca', font)
    draw.text((12, 40), 'FINAL', '#f3bd77', font)
    draw.text((532, 40), 'CLAY', '#bdc9db', font)
    poses = set()
    for row, (module, label) in enumerate(MODULES.items()):
        name = f'{module.upper()}     /     {label}'
        pair = captures[2 * row:2 * row + 2]
        colour, clay = (shot[2] for shot in pair)
        for key in ('camera.position', 'camera.target', 'camera.fov_y_degrees',
                    'render.coverage.monument_parts', 'render.coverage.monument_walk'):
            assert colour[key] == clay[key], (name, key, colour[key], clay[key])
        poses.add(colour['camera.position'])
        y = 64 + row * 332
        draw.text((12, y + 4), f'{row + 1:02}     {name}', '#ffffff', font)
        print(name, *(path.name for _, path, _ in pair))
        images = []
        for col, (_, path, fields) in enumerate(pair):
            mode = ('final', 'clay')[col]
            assert fields['render.debug_mode'] == mode and fields['world.seed'] == '1448040515', path
            assert fields['camera.inside_solid'] == fields['camera.third_person'] == 'false', path
            if module == 'walkway':
                assert fields['player.on_ground'] == 'true' and fields['player.floating'] == 'false', path
            for key in ('monument_missing', 'live_missing', 'far_missing', 'live_duplicates',
                        'live_pending', 'far_pending'):
                assert fields['render.coverage.' + key] == '0', (path, key)
            for key in ('monument_parts', 'monument_walk', 'monument_draws'):
                assert int(fields['render.coverage.' + key]) > 0, (path, key)
            image = check_image(path.with_suffix('.png'), mode)
            images.append(image)
            sheet.paste(image, (12 + col * 520, y + 32))
        check_features(module, *images)
    assert len(poses) == len(MODULES), poses
    sheet.save(run / 'modules.png')
    print(run / 'modules.png')


if __name__ == '__main__':
    if len(sys.argv) > 2:
        sys.exit('usage: test_planet_modules_e2e.py [RUN_DIR]')
    if len(sys.argv) == 2:
        directory = Path(sys.argv[1])
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-modules-'))
        subprocess.run(['scripts/run-scene.sh', '--scene-file', 'docs/visual/planet-modules.dsl',
                        '--run-dir', directory, '--timeout', '1800', '--no-trace'], check=True)
    verify(directory)
