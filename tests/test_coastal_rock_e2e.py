"""Check natural Pine Bay rocks, edited support, shadows and lit water previews."""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops


def verify(root):
    reports = sorted((root / 'screenshots').glob('*.txt'))
    assert len(reports) == 13
    frames, fields = [], []
    for i, path in enumerate(reports):
        info = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        fields.append(info)
        assert info["format.version"] == "20", path
        assert info['camera.inside_solid'] == 'false', path
        assert info['coverage.cube.local_terrain_ready'] == 'true', path
        assert info['coverage.cube.visual_ready'] == 'true', path
        assert int(info['render.coverage.main_target_lod_missing_sections']) == 0, path
        if i == 7:
            assert int(info['render.coverage.main_water_draws']) > 0, path
            assert info['environment.eyes_submerged'] == 'false', path
            assert info['environment.underwater'] == 'false', path
        assert info['render.debug_mode'] == ('shadow' if 3 <= i <= 5 else 'final'), path
        assert int(info['render.coastal_rock.previews']) == int(i in (10, 11)), path
        natural = i < 7 or i == 8
        # Two shelf rocks enter the frustum. Only the nearest switches LOD.
        assert int(info['render.coastal_rock.visible']) == (2 if natural else 0), path
        if natural:
            site = '0,152662,130105,83' if i == 4 else '0,152662,130103,83'
            assert info['render.coastal_rock.site'] == site, path
            assert int(info['render.coastal_rock.near']) == int(i != 1), path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            frames.append(image.convert('RGB'))
    assert fields[0]['render.coastal_rock.center'] == fields[8]['render.coastal_rock.center']
    assert any(int(row['render.coastal_rock.shadows']) for row in fields[3:6])
    assert float(fields[6]['weather.fog_density']) > float(fields[0]['weather.fog_density'])
    assert [r['environment.underwater'] for r in fields[9:]] == ['false', 'false', 'true', 'true']

    def changed(a, b, box):
        delta = ImageChops.difference(frames[a].crop(box), frames[b].crop(box))
        return sum(delta.convert('L').histogram()[30:])

    # Same camera, two times of day. Sample the left wall of the crack.
    assert changed(0, 2, (565, 320, 620, 415)) > 2500
    # The cast shadow beside the foot moves when the foundation changes.
    foot = (496, 440, 548, 487)
    assert changed(3, 4, foot) > 180
    assert changed(3, 5, foot) < 80
    # Compare with the empty ocean above and below the waterline, then dive.
    assert changed(9, 10, (550, 290, 730, 360)) > 2500
    assert changed(9, 10, (550, 420, 730, 520)) > 2500
    assert changed(11, 12, (540, 245, 740, 410)) > 2500
    print('Coastal rock replay passed', root)


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='pine-bay-crag-'))
    print(root, flush=True)
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file', 'docs/visual/pine-bay-crag.dsl',
                    '--run-dir', root, '--timeout', '240'], check=True)
    verify(root)
