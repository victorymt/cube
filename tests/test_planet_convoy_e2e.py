"""Track small moving silhouettes against a fixed section of the crown."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageFilter, ImageStat


def verify(run):
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 12, run
    poses, times, frames = [], [], []
    for path in reports:
        fields = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert fields['camera.inside_solid'] == 'false', path
        assert fields['render.coverage.far_missing'] == '0', path
        poses.append((fields['camera.position'], fields['camera.target']))
        times.append(float(fields['weather.simulation_time']))
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720)
            frames.append(image.convert('L'))
    assert len(set(poses)) == 3
    assert len(set(poses[:6])) == len(set(poses[6:9])) == len(set(poses[9:])) == 1
    assert all(a < b for a, b in zip(times, times[1:]))

    # The sky darkens over time. Find narrow silhouettes by contrast to
    # their own surroundings, omitting the HUD, horizon and orbital belt.
    contrasts = []
    for frame in frames[:6]:
        sky = frame.crop((0, 85, 820, 405))
        contrasts.append(ImageChops.subtract(sky.filter(ImageFilter.GaussianBlur(6)), sky))
    static = contrasts[0]
    for diff in contrasts[1:]:
        static = ImageChops.darker(static, diff)
    tracks = []
    for t, diff in zip(times, contrasts):
        moving = ImageChops.subtract(diff, static)
        # Once all three ships clear the orbital belt, exclude the belt
        # itself. Its contrast increases when the cloud bank clears.
        if t > 8.8:
            moving.paste(0, (0, 0, 470, moving.height))
        mask = moving.point(lambda p: 255 if p >= 28 else 0).filter(ImageFilter.MaxFilter(7))
        columns = mask.resize((mask.width, 1), Image.Resampling.BOX).tobytes()
        start = None
        centres = []
        for x, count in enumerate(columns + b'\x00'):
            if count > 3:
                if start is None:
                    start = x
            elif start is not None:
                if x - start > 8:
                    centres.append((x + start) / 2)
                start = None
        if len(centres) == 3:
            tracks.append(centres)
    assert len(tracks) >= 4, tracks
    for lane in zip(*tracks):
        assert all(b > a + 15 for a, b in zip(lane, lane[1:])), lane
        assert lane[-1] - lane[0] > 140, lane

    rim = (820, 85, 1050, 370)

    def edges(frame):
        patch = frame.crop(rim).filter(ImageFilter.FIND_EDGES).crop((1, 1, 229, 284))
        return patch.point(lambda p: 255 if p >= 72 else 0)

    first = edges(frames[0])
    contrast = ImageStat.Stat(first).mean[0]
    assert contrast > 5
    for frame in frames[1:6]:
        common = ImageChops.multiply(first, edges(frame))
        assert ImageStat.Stat(common).mean[0] > .8 * contrast
    print('Convoy tracks passed', tracks, run)


if __name__ == '__main__':
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-convoy-'))
        print(directory, flush=True)
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-convoy.dsl', '--run-dir', directory,
                        '--timeout', '420'], check=True)
        verify(directory)
