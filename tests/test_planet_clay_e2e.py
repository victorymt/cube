"""Check the live horizon and geometry in paired normal and clay captures."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log
    assert 'DEBUG_CONTROL hud visible=0' in log and 'DEBUG_CONTROL hud visible=1' in log
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 21, (run, len(reports))
    fields = [dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
              for path in reports]
    for index in range(0, 20, 2):
        colour, clay = fields[index:index + 2]
        assert colour['render.debug_mode'] == 'final' and clay['render.debug_mode'] == 'clay'
        assert clay['camera.inside_solid'] == 'false'
        for key in ('camera.position', 'camera.target', 'camera.fov_y_degrees', 'weather.name'):
            assert colour[key] == clay[key], (index, key)
        for key in ('far_missing', 'live_missing', 'live_duplicates', 'target_missing_sections',
                    'monument_missing', 'far_pending', 'live_pending'):
            assert colour['render.coverage.' + key] == clay['render.coverage.' + key] == '0', (index, key)
        for key in ('far_patches', 'far_faces', 'far_draws', 'far_water', 'live_requested',
                    'main_solid_triangles', 'main_flora_triangles', 'main_water_triangles',
                    'active_exact', 'active_half', 'active_quarter', 'monument_parts'):
            assert colour['render.coverage.' + key] == clay['render.coverage.' + key], (index, key)
        assert int(clay['render.coverage.far_patches']) > 0
        with Image.open(reports[index + 1].with_suffix('.png')) as image:
            r, g, b = image.convert('RGB').split()
            assert not ImageChops.difference(r, g).getbbox(), index
            assert not ImageChops.difference(r, b).getbbox(), index
            assert ImageStat.Stat(r).stddev[0] > 10, index
        with Image.open(reports[index].with_suffix('.png')) as image:
            r, g, b = image.convert('RGB').split()
            assert ImageChops.difference(r, b).getextrema()[1] > 20, index
    assert int(fields[1]['render.coverage.main_flora_triangles']) > 0
    assert int(fields[15]['render.coverage.monument_walk']) > 0
    assert fields[19]['render.coverage.far_faces'] == '63'
    assert fields[20]['render.debug_mode'] == 'final'
    with Image.open(reports[18].with_suffix('.png')) as clean, \
            Image.open(reports[20].with_suffix('.png')) as hud:
        w, h = hud.size
        area = (w // 3, h - 54, w * 2 // 3, h)
        changed = ImageChops.difference(clean.convert('RGB'), hud.convert('RGB')).crop(area)
        assert max(ImageStat.Stat(changed).mean) > 10, 'hotbar not restored'
    print('Ten paired views passed, with the same cameras, LODs and geometry. HUD restored.', run)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-clay-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-clay.dsl', '--run-dir', directory,
                        '--timeout', '900'], check=True)
        verify(directory)
