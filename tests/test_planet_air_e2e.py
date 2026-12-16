"""Compare the same mountain pass and the same orbital view over a day."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat


def verify(run):
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 16, run
    frames = []
    for path in reports:
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['camera.inside_solid'] == 'false', path
        assert fields['render.coverage.far_missing'] == '0', path
        with Image.open(path.with_suffix('.png')) as img:
            assert img.size == (1280, 720), path
            frames.append(img.convert('RGB'))

    def mean(index, rect):
        return ImageStat.Stat(frames[index].crop(rect)).mean

    # An opaque crown between two bands of blue sky, with the distant
    # orbital rail below it. The clear air must leave the aperture readable.
    crown = mean(2, (620, 265, 657, 275))
    for strip in ((620, 236, 657, 246), (620, 290, 657, 300)):
        assert mean(2, strip)[2] > crown[2] + 27, 'lost ring silhouette'
    dawn = mean(0, (165, 232, 241, 321))
    assert dawn[0] > dawn[2] + 12, 'missing warm horizon'

    # Dawn and dusk illuminate opposite sides of the disc. Compare
    # corresponding land and sea patches, avoiding the crosshair and HUD.
    left = (485, 391, 567, 497)
    right = (716, 391, 810, 497)
    assert mean(9, left)[1] > mean(9, right)[1] + 35, 'missing sunrise'
    assert mean(13, right)[1] > mean(13, left)[1] + 35, 'missing sunset'
    for side in (left, right):
        assert mean(11, side)[1] > mean(15, side)[1] + 70, 'lost day/night contrast'
    limb = mean(11, (596, 224, 680, 234))
    assert limb[2] > limb[0] + 15 and limb[2] > 32, 'missing atmosphere'
    assert max(mean(11, (210, 245, 325, 435))) < 6, 'air extends into space'
    print('Planetary aerial perspective passed', run)


if __name__ == '__main__':
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-air-'))
        print(directory, flush=True)
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-air.dsl', '--run-dir', directory,
                        '--timeout', '420'], check=True)
        verify(directory)
