"""Check foreground and background occlusion during a radial cloud crossing.

The old water-only depth snapshot let cloud behind a ship cover its hull.
Compare near nacelles, distant terrain and clear controls on the same flight.
The weather layer bounds enclose its moving billows. They are not a depth probe.
"""
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat


def check_ship(frame, path):
    # At this pitch, both orange engine housings stay a few metres from the eye.
    # A gray cloud projected over the whole frame erases their chroma.
    for left, right in ((535, 635), (643, 755)):
        housing = frame.crop((left, 324, right, 394))
        count = sum(n for n, (r, g, b) in housing.getcolors(housing.width * housing.height)
                    if r > 95 and r > 1.2*g and g > 1.2*b)
        assert count > 250, (path, 'engine hidden behind cloud', left, count)
    hull = ImageStat.Stat(frame.crop((590, 324, 689, 390)).convert('L'))
    assert hull.stddev[0] > 23, (path, 'flat hull', hull.stddev[0])


def verify(run):
    log = (run / 'game.log').read_text()
    assert 'DEBUG_SCRIPT exit code=0' in log and log.count('ship begin ok') == 1
    assert log.count('teleport ok') == 1
    assert 'surface address ok' not in log and 'load result' not in log
    reports = sorted((run / 'screenshots').glob('*.txt'))
    assert len(reports) == 17, (run, len(reports))
    frames, heights, travel, poses = [], [], [], []
    for i, path in enumerate(reports):
        s = dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)
        assert s['player.driving'] == s['camera.third_person'] == 'true', path
        assert s['camera.inside_solid'] == 'false', path
        assert s['ship.waits'] == s['ship.contacts'] == '0', path
        for k in ('live_missing', 'far_missing', 'live_duplicates'):
            assert int(s['render.coverage.' + k]) == 0, (path, k)
        assert int(s['render.coverage.far_patches']) > 0, path
        poses.append((s['camera.position'], s['camera.target']))
        eye = float(s['camera.position'].split(',')[1])
        heights.append(float(s['player.position'].split(',')[1]))
        travel.append(float(s['ship.travelled']))
        if i in (0, 12):
            assert s['weather.cloud_layer_count'] == '0', path
        else:
            assert s['weather.cloud_layer_0_name'] == 'Cumulus', path
            assert float(s['weather.cloud_layer_0_coverage']) > .95, path
            base = float(s['weather.cloud_reference_y']) + float(s['weather.cloud_base_height'])
            cap = base + float(s['weather.cloud_thickness'])
            if i in (1, 2, 16):
                assert eye < base, path
            elif i in (3, 4, 5, 6, 14, 15):
                assert base < eye < cap, path
            else:
                assert eye > cap, path
        with Image.open(path.with_suffix('.png')) as image:
            assert image.size == (1280, 720), path
            frame = image.convert('RGB')
            if i not in (11, 12):
                check_ship(frame, path)
            frames.append(frame)

    assert poses[0] == poses[1] and poses[11] == poses[12]
    assert abs(heights[5] - heights[14]) < 12 and abs(heights[4] - heights[15]) < 12
    assert all(a < b for a, b in zip(heights[1:11], heights[2:12]))
    assert all(a > b for a, b in zip(heights[12:], heights[13:]))
    assert travel == sorted(travel) and travel[0] == 0 and travel[-1] > 10000
    radial = sum(abs(a-b) for a, b in zip(heights, heights[1:]))
    assert abs(radial - travel[-1]) < .2, (radial, travel[-1])

    def region(i, box):
        return ImageStat.Stat(frames[i].crop(box).convert('L'))

    # The clear forest is shaded from below the deck. While the ship stays
    # visible inside it, the distant ridge loses its contrast in both directions.
    forest = (110, 400, 455, 553)
    ridge = (80, 270, 465, 440)
    assert region(1, forest).mean[0] < region(0, forest).mean[0] - 10
    for i in (4, 15):
        assert region(i, ridge).stddev[0] < .5 * region(2, ridge).stddev[0], reports[i]
    for i in (7, 13):
        assert region(i, ridge).stddev[0] > 25, reports[i]

    # At the same altitude on both legs, the sky opens over the right-hand
    # cell first. A uniform ceiling across the whole deck fails this check.
    def blue_gap(i, box):
        red, _, blue = ImageStat.Stat(frames[i].crop(box)).mean
        return blue - red

    left, right = (52, 90, 243, 250), (760, 90, 1020, 250)
    for i in (5, 14):
        assert blue_gap(i, right) > blue_gap(i, left) + 30, reports[i]
        assert region(i, forest).mean[0] > 170, reports[i]
    for i in (4, 15):
        assert max(blue_gap(i, left), blue_gap(i, right)) < 60, reports[i]
    for i in (7, 13):
        assert min(blue_gap(i, left), blue_gap(i, right)) > 80, reports[i]
    # When a ray grazes the spherical cloud base, switching abruptly from one
    # sample interval to two leaves a diagonal seam on the upper surface.
    # Average each short scanline to suppress the ray jitter before comparing.
    peaks = []
    for x in range(1040, 1248, 16):
        strip = frames[6].crop((x, 395, x+16, 440)).convert('L')
        rows = [ImageStat.Stat(strip.crop((0, y, 16, y+1))).mean[0]
                for y in range(strip.height)]
        peaks.append(max(abs(a-b) for a, b in zip(rows, rows[1:])))
    assert median(peaks) < 4.0, ('cloud tangent seam', reports[6], peaks)

    # Releasing the cloud override at the same high camera reveals the ground.
    assert region(11, forest).mean[0] > region(12, forest).mean[0] + 15
    print(f'Cloud crossing verified over {travel[-1]:.2f} m, ship visible on both legs')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix='planet-cloud-flight-'))
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file',
                        'docs/visual/planet-cloud-flight.dsl', '--run-dir', directory,
                        '--timeout', '600'], check=True)
        verify(directory)
