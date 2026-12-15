"""V9.0. Compare GPU hits with an independently rasterized surface in Pine Bay.

Run from the repository root after make. Retain all captures for inspection.
This exercises the opaque pass, not collision, shadow casting or editing.
"""
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops

PATHS = ('v8', 'mesh16', 'dda16', 'mesh32', 'dda32')
ROCK = '209.35 109.85 344 3'
CASES = {
    'walk': ('', 1),
    'front': ('210.85 109.8 350 3.141593 0', 1),
    'grazing': ('215.35 109.8 346.1 -1.70 0', 1),
    'inside': ('210.85 109.8 346.7 3.141593 0', 1),
    'buried': ('210.85 110 350 3.141593 -0.42', 1),
    'far': ('210.85 112 361 3.141593 -0.15', 1),
    'overlap': ('210.85 109.8 350 3.141593 0', 27),
}


def capture(root, path):
    lines = []
    labels = []
    for case, (camera, count) in CASES.items():
        if camera:
            lines.extend(['fly on', f'teleport {camera}', 'wait until stream.cube.local_terrain_ready timeout 360'])
        rock = ROCK if case != 'buried' else '209.35 108 344 3'
        for view in ('off', 'final', 'mask', 'normal', 'depth', 'steps'):
            if view == 'off' or (view == 'steps' and not path.startswith('dda')):
                lines.append('render rock off')
            else:
                lines.append(f'render rock {path} {view} {rock} {count}')
            lines.append('screenshot')
            labels.append((case, view))
    lines.extend(['fly off', 'surface address 0 1880 1766 2 3.14 -0.08',
                  'wait until player.velocity.y == 0 timeout 300',
                  f'render rock {path} final {ROCK} 1', 'input 1 0 0 1 600'])
    for step in (30, 60, 90, 120, 300, 600):
        lines.extend([f'wait until player.input_frames <= {600-step} timeout 360',
                      'assert stream.cube.local_terrain_ready && render.coverage.main_drawn_sections > 0', 'screenshot'])
        labels.append(('motion', str(step)))
    lines.extend(['render rock off', 'assert render.window_isolated'])
    dest = root / path
    subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file', 'docs/visual/pine-bay-rock.dsl',
                    '--append-dsl', '\n'.join(lines), '--run-dir', dest], check=True)
    files = sorted((dest / 'screenshots').glob('*.png'))
    assert len(files) == len(labels)
    for label, f in zip(labels, files):
        (dest / ('-'.join(label) + '.png')).symlink_to(f)


def image(folder, case, view):
    with Image.open(folder / f'{case}-{view}.png') as frame:
        assert frame.size == (1280, 720)
        return frame.convert('RGB')


def mask(folder, case):
    r, g, b = image(folder, case, 'mask').split()
    return ImageChops.darker(ImageChops.darker(r, b), ImageChops.invert(g)).point(lambda x: 255 if x > 240 else 0)


def verify_lod(root):
    # Visit the same midpoint in both directions. Each pass keeps the last
    # detail level until the camera crosses the opposite threshold.
    route = [(350, 'mesh32'), (359, 'mesh32'), (362, 'mesh16'),
             (359, 'mesh16'), (350, 'mesh32')]
    images = {}
    for mode in ('mesh16', 'mesh32', 'lod'):
        lines = ['fly on', f'render rock {mode} mask {ROCK} 1']
        for z, _ in route:
            lines.extend([f'teleport 210.85 109.8 {z} 3.141593 0',
                          'wait until stream.cube.local_terrain_ready timeout 360', 'screenshot'])
        folder = root / f'route-{mode}'
        subprocess.run(['scripts/run-scene.sh', '--no-trace', '--scene-file', 'docs/visual/pine-bay-rock.dsl',
                        '--append-dsl', '\n'.join(lines), '--run-dir', folder], check=True)
        files = sorted((folder / 'screenshots').glob('*.png'))
        assert len(files) == len(route)
        images[mode] = []
        for i, file in enumerate(files):
            (folder / f'{i}-mask.png').symlink_to(file)
            images[mode].append(mask(folder, i))
    for i, (_, expected) in enumerate(route):
        close, far = images['mesh32'][i], images['mesh16'][i]
        assert ImageChops.difference(close, far).histogram()[255] > 10
        assert not ImageChops.difference(images['lod'][i], images[expected][i]).getbbox(), (i, expected)


def verify(root):
    poses = {}
    for path in PATHS:
        folder = root / path
        assert 'GAME_WINDOW mode=hidden backend=wayland' in (folder / 'game.log').read_text()
        for f in folder.glob('*.png'):
            text = f.resolve().with_suffix('.txt').read_text()
            info = dict(line.split('=', 1) for line in text.splitlines() if '=' in line)
            assert info['coverage.cube.local_terrain_ready'] == 'true', f
            assert info['camera.inside_solid'] == 'false', f
            pose = tuple(info[k] for k in ('camera.position', 'camera.target', 'capture.simulation_tick'))
            assert pose == poses.setdefault(f.name, pose), (f, pose, poses[f.name])
        front = mask(folder, 'front')
        assert all(front.getpixel((x, 358)) for x in (550, 735))
        assert bool(front.getpixel((650, 358))) == (path == 'v8')
        assert mask(folder, 'buried').histogram()[255] < front.histogram()[255]*0.8
        if path != 'v8':
            # Through the aperture we must see the original forest, away from the reticle.
            delta = ImageChops.difference(image(folder, 'front', 'off'), image(folder, 'front', 'final'))
            assert max(delta.crop((649, 351, 658, 358)).convert('L').getextrema()) <= 5
    for n in (16, 32):
        mesh, dda = root / f'mesh{n}', root / f'dda{n}'
        for case in CASES:
            a, b = mask(mesh, case), mask(dda, case)
            common = ImageChops.darker(a, b)
            hits = common.histogram()[255]
            mismatch = ImageChops.difference(a, b).histogram()[255]
            assert hits > 3000 and mismatch <= max(8, hits*0.001), (n, case, hits, mismatch)
            errors = []
            for view in ('final', 'normal', 'depth'):
                delta = ImageChops.difference(image(mesh, case, view), image(dda, case, view))
                r, g, b = delta.split()
                peak = ImageChops.lighter(ImageChops.lighter(r, g), b)
                errors.append(sum(peak.histogram(mask=common)[3:]))
            # R8 depth encodes 16 metres. MSAA at distant shared edges can mix depths.
            assert max(errors[:2]) < hits*0.004 and errors[2] < hits*0.02, (case, errors)
            steps = image(dda, case, 'steps').getchannel('G').histogram(mask=common)
            assert sum(steps[1:3*n+1]) >= hits*0.99
            prefix = 0
            for i, count in enumerate(steps):
                prefix += count
                if prefix >= hits*0.95:
                    break
            print(n, case, hits, mismatch, *errors, i, flush=True)


if __name__ == '__main__':
    root = Path(tempfile.mkdtemp(prefix='micro-rock.'))
    print(root, flush=True)
    for path in PATHS:
        capture(root, path)
    verify(root)
    verify_lod(root)
