"""Compare a 720p planet-moire replay to the same poses rendered at 1440p.

Each target pose has its own reference. Temporal error therefore includes only
changes that disagree with the high-resolution sequence. Measure strong edges
from the reference so a blurred image cannot win by suppressing all variation.
Requires Pillow and NumPy. No display or GPU access is needed to score a replay.
"""
import argparse
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE = (1280, 720)
# Each sequence has one still followed by three small lateral movements.
CROPS = {
    'mountain': (0, (350, 400, 785, 680)),
    'ring': (0, (409, 85, 905, 293)),
    'slope': (0, (12, 565, 263, 695)),
    'wall-left': (4, (45, 70, 422, 415)),
    'wall-right': (4, (850, 90, 1240, 398)),
    'waterline': (4, (561, 414, 711, 454)),
    'rift-water': (4, (585, 422, 697, 462)),
    'forest': (8, (95, 78, 1185, 672)),
    'birch': (8, (250, 235, 475, 633)),
    'meadow': (8, (463, 460, 1136, 691)),
}
CAMERA = ('camera.position', 'camera.target', 'camera.fov_y_degrees',
          'camera.third_person', 'camera.light', 'camera.fog', 'camera.exposure',
          'capture.simulation_tick', 'weather.simulation_time',
          'world.seed', 'world.day_time', 'world.surface_id',
          'world.dimension', 'render.debug_mode', 'render.distance_chunks',
          'render.graphics_quality', 'weather.phenomenon')


def require(ok, *message):
    if not ok:
        raise ValueError(' '.join(map(str, message)))


def fields(path):
    return dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)


def reports(run, scale):
    captures = []
    manifest = fields(run / 'manifest.txt')
    size = tuple(n * scale for n in SIZE)
    require(manifest['ok'] == 'true' and manifest['status'] == '0', 'bad run', run)
    require(manifest['capture_count'] == manifest['report_count'] == '12', 'truncated run', run)
    require(manifest['framebuffer'] == f'{size[0]}x{size[1]}', 'wrong framebuffer', run)
    log = (run / 'game.log').read_text()
    require('DEBUG_SCRIPT exit code=0' in log, 'bad exit', run)
    files = sorted((run / 'screenshots').glob('*.txt'))
    require(len(files) == len(list((run / 'screenshots').glob('*.png'))) == 12, 'expected 12 pairs', run)
    order = re.findall(r'^DEBUG_CONTROL capture ok png=screenshots/(\S+) report=screenshots/(\S+)', log, re.M)
    require(order == [(f.with_suffix('.png').name, f.name) for f in files], 'capture order', run)
    for i, file in enumerate(files):
        data = fields(file)
        require(data['world.seed'] == '1448040515' and data['render.debug_mode'] == 'final', file)
        require(data['camera.inside_solid'] == 'false' and data['world.day_time'] == '0.405000', file)
        require(data['camera.photo'] == 'true' and data['weather.phenomenon'] == 'Clear', file)
        require(data['capture.simulation_tick'] == data['chunks.simulation_tick'], 'stale snapshot', file)
        require(float(data['camera.fov_y_degrees']) == (70, 102, 78)[i // 4], 'unexpected lens', file)
        for key in ('far_pending', 'live_pending', 'far_missing', 'live_missing',
                    'live_duplicates', 'monument_missing', 'target_missing_sections'):
            require(data['render.coverage.' + key] == '0', 'incomplete coverage', key, file)
        if i % 4:
            previous = captures[-1][1]
            require(data['camera.position'] != previous['camera.position'], 'camera stationary', file)
            require(data['capture.simulation_tick'] == previous['capture.simulation_tick'],
                    'simulation advanced in photo mode', file)
        path = file.with_suffix('.png')
        require(data['image.path'] == f'screenshots/{path.name}', 'image/report mismatch', file)
        with Image.open(path) as image:
            require(image.size == size, 'wrong image dimensions', path)
        captures.append((path, data))
    return captures


def ensure_matching(a, b):
    for (_, first), (path, second) in zip(a, b):
        for key in CAMERA:
            require(first[key] == second[key], path, key, first[key], '!=', second[key])


def load(report, scale=1):
    with Image.open(report[0]) as source:
        image = source.convert('RGB')
    if scale > 1:
        return image.resize(SIZE, Image.Resampling.LANCZOS)
    return image


def luma(image):
    rgb = np.asarray(image, dtype=np.float32)
    return .2126 * rgb[..., 0] + .7152 * rgb[..., 1] + .0722 * rgb[..., 2]


def spatial_box(image, radius):
    """Separable box blur on signed luma, separately for each pose."""
    for axis in (1, 2):
        x = np.moveaxis(image, axis, -1)
        x = np.pad(x, ((0, 0), (0, 0), (radius + 1, radius)), mode='reflect')
        summed = np.cumsum(x, axis=-1, dtype=np.float64)
        window = 2 * radius + 1
        image = np.moveaxis((summed[..., window:] - summed[..., :-window]) / window, -1, axis)
    return image


def rms(image):
    return float(np.sqrt(np.mean(np.square(image), dtype=np.float64)))


def metrics(reference, samples, *, edge_required=True):
    # Units are levels of gamma-encoded 8-bit luma, for these crops only.
    # Differences are signed before squaring. A uniform exposure bias affects
    # the static metric but cancels from the temporal residual.
    residual = samples - reference
    change = np.diff(residual, axis=0)
    band = spatial_box(residual, 1) - spatial_box(residual, 4)
    dot = energy = 0.
    edges = 0
    for axis in (1, 2):
        original = np.diff(reference, axis=axis)
        trial = np.diff(samples, axis=axis)
        strong = np.abs(original) >= 16
        edges += int(np.count_nonzero(strong))
        dot += float((original[strong] * trial[strong]).sum(dtype=np.float64))
        energy += float(np.square(original[strong]).sum(dtype=np.float64))
    if edge_required:
        require(edges > 200, 'crop lacks strong reference edges', edges)
    return {'still_rmse': rms(residual), 'motion_rmse': rms(change), 'bias': float(np.mean(residual)),
            'band_rmse': rms(band), 'band_motion_rmse': rms(np.diff(band, axis=0)),
            'edge_gain': dot / energy if edges > 200 else None, 'edge_samples': edges}


def compare(base, reference, candidate=None, *, blur=False, out=None):
    groups = {'baseline': reports(base, 1)}
    for label, path, scale in [('reference', reference, 2), ('candidate', candidate, 1)]:
        if path is None:
            continue
        require((base / 'scene.dsl').read_bytes() == (path / 'scene.dsl').read_bytes(),
                'different scripts', base, path)
        require(fields(base / 'manifest.txt')['renderer'] == fields(path / 'manifest.txt')['renderer'],
                'different renderers', base, path)
        groups[label] = reports(path, scale)
        ensure_matching(groups['baseline'], groups[label])
    if blur:
        groups['blur-1px'] = groups['baseline']
    result = {}
    for start in range(0, 12, 4):
        group_frames = {}
        for key, entries in groups.items():
            group_frames[key] = []
            for i in range(start, start + 4):
                if key == 'blur-1px':
                    frame = group_frames['baseline'][i - start].filter(ImageFilter.GaussianBlur(radius=1))
                else:
                    frame = load(entries[i], 2 if key == 'reference' else 1)
                group_frames[key].append(frame)
        for name, (group, box) in CROPS.items():
            if group != start:
                continue
            frames = {key: [im.crop(box) for im in images] for key, images in group_frames.items()}
            if out:
                make_sheet(out / (name + '.png'), frames)
            anchor = np.stack([luma(image) for image in frames.pop('reference')])
            result[name] = {key: metrics(anchor, np.stack([luma(image) for image in items]),
                                         edge_required=name != 'rift-water')
                            for key, items in frames.items()}
    return result


def make_sheet(path, frames):
    first = frames['reference'][0]
    width, height = min(366, first.width), min(280, first.height)
    x, y = (first.width - width) // 2, (first.height - height) // 2
    extent = (x, y, x + width, y + height)
    sheet = Image.new('RGB', (width * len(frames), 2 * height + 40), '#101722')
    draw = ImageDraw.Draw(sheet)
    for i, (key, sequence) in enumerate(frames.items()):
        shot = sequence[0].crop(extent)
        error = ImageChops.difference(shot, first.crop(extent)).point(lambda v: 4 * v)
        draw.text((i * width + 4, 3), key)
        draw.text((i * width + 4, height + 23), '4x absolute RGB error')
        sheet.paste(shot, (i * width, 20))
        sheet.paste(error, (i * width, height + 40))
    sheet.save(path)


def self_test():
    y, x = np.indices((96, 160))
    frames = np.asarray([40 + 125 * ((x + k) % 12 < 5) + 32 * (y % 16 < 5) for k in range(4)], dtype=np.float32)
    ideal = metrics(frames, frames)
    require(ideal['edge_gain'] == 1 and ideal['still_rmse'] == ideal['motion_rmse'] == 0, 'identity')
    constant = metrics(frames, frames + 15)
    require(constant['motion_rmse'] == 0 and constant['still_rmse'] == 15, 'static shift')
    require(constant['band_rmse'] == constant['band_motion_rmse'] == 0, 'uniform bias')
    ripples = metrics(frames, frames + 8 * np.cos(x * np.pi / 4))
    require(ripples['band_rmse'] > 4 and ripples['band_motion_rmse'] < 1e-8, 'static ripples')
    alternating = metrics(frames, frames + np.array([3, -3, 3, -3])[:, None, None])
    require(alternating['motion_rmse'] == 6 and alternating['still_rmse'] == 3, 'phase changes')
    soft = metrics(frames, (frames + np.roll(frames, 1, axis=2)) / 2.)
    require(soft['edge_gain'] < .75 and soft['still_rmse'] > 0, 'blur not detected')
    require(metrics(frames, 2 * frames)['edge_gain'] == 2, 'oversharpening not detected')
    flat = np.zeros_like(frames)
    require(metrics(flat, flat, edge_required=False)['edge_gain'] is None, 'flat water')
    pose = dict.fromkeys(CAMERA, '0')
    for key in CAMERA:
        try:
            ensure_matching([('a', pose)], [('b', {**pose, key: '1'})])
        except ValueError:
            continue
        raise AssertionError(f'failure to detect a mismatch in {key}')


def show(results, path=None):
    print(f'{"region":>16} {"version":>12} {"still":>9} {"motion":>9} {"band":>9} {"Δband":>9} {"edge gain":>10} {"bias":>8}')
    for region, row in results.items():
        for label, item in row.items():
            edge = '-' if item['edge_gain'] is None else f"{item['edge_gain']:.3f}"
            print(f"{region:>16} {label:>12} {item['still_rmse']:9.3f} {item['motion_rmse']:9.3f} "
                  f"{item['band_rmse']:9.3f} {item['band_motion_rmse']:9.3f} {edge:>10} {item['bias']:8.3f}")
    if path:
        path.write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path, nargs='?')
    parser.add_argument('reference', type=Path, nargs='?')
    parser.add_argument('candidate', type=Path, nargs='?')
    parser.add_argument('--blur-control', action='store_true')
    parser.add_argument('--self-test', action='store_true', help='check the metrics without replay data')
    parser.add_argument('--out', type=Path, help='write JSON and a 1:1 contact sheet per crop')
    args = parser.parse_args()
    self_test()
    if args.self_test:
        print('Camera matching, brightness, movement, bands, blur and edge gain checks passed')
    else:
        if not (args.baseline and args.reference):
            parser.error('specify both baseline and reference')
        if args.out:
            args.out.mkdir(exist_ok=True, parents=True)
        results = compare(args.baseline, args.reference, args.candidate,
                          blur=args.blur_control, out=args.out)
        show(results, args.out and args.out / 'results.json')
