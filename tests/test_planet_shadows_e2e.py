"""Check the moving shadow of the crown, viaduct and alpine divide."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat


def verify(run):
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 14, run
    shots = []
    views = []
    for i, path in enumerate(reports):
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['render.debug_mode'] == ('final', 'shadow')[i % 2], path
        assert fields['camera.inside_solid'] == 'false', path
        assert fields['render.coverage.far_missing'] == '0', path
        assert int(fields['render.coverage.far_draws']) > 0, path
        views.append((fields['camera.position'], fields['camera.target']))
        first = 0 if i < 6 else 6 if i < 10 else 10
        assert views[-1] == views[first], path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            shots.append(image.convert('RGB'))

    def shade(frame, region):
        # Exclude open water and sky, which retain their normal colours.
        patch = shots[frame].crop(region)
        data = patch.tobytes()
        samples = zip(data[::3], data[1::3], data[2::3])
        return sum(max(rgb) < 180 and max(rgb)-min(rgb) < 4
                   for rgb in samples) / (patch.width*patch.height)

    ring = (245, 350, 420, 425)
    span = (565, 265, 650, 317)
    ridge = (785, 448, 917, 541)
    assert shade(5, ring) > shade(3, ring) + .09, 'no afternoon ring arc'
    assert shade(7, span) > shade(9, span) + .5, 'no moving viaduct shadow'
    assert shade(13, ridge) > shade(11, ridge) + .45, 'missing mountain shadow'
    assert ImageStat.Stat(shots[10].crop(ridge)).mean[1] > (
        ImageStat.Stat(shots[12].crop(ridge)).mean[1] + 20), 'unshaded snow'
    print('Planetary shadows passed', run)


if __name__ == '__main__':
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-shadows-'))
        print(directory, flush=True)
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-shadows.dsl', '--run-dir', directory,
                        '--timeout', '420'], check=True)
        verify(directory)
