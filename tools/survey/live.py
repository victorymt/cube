"""Run shortlisted camera DSLs on the GPU, then verify and review them offline."""
from functools import wraps
import hashlib
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

from photography import scene_text
from verify import verify


ROOT = Path(__file__).resolve().parents[2]
ADDRESS = re.compile(r'DEBUG_CONTROL surface address ok face=(\d+) u=(\d+) v=(\d+) '
                     r'radial=(-?\d+) altitude=(\S+) sample_elevation=(\S+) position=(\S+)')
CAPTURE = re.compile(r'DEBUG_CONTROL capture ok png=screenshots/([\w.-]+)\.png '
                     r'report=screenshots/\1\.txt')
ZERO = ('far_pending', 'far_missing', 'live_pending', 'live_missing', 'live_duplicates',
        'monument_missing', 'landscape_pending', 'target_missing_sections',
        'main_target_lod_missing_sections', 'shadow_target_lod_missing_sections')


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def _evidence_errors(function):
    @wraps(function)
    def checked(*args, **kwargs):
        try:
            return function(*args, **kwargs)
        except (KeyError, IndexError, TypeError, AttributeError, OverflowError) as error:
            raise ValueError(f'incomplete or malformed survey evidence: {error}') from error
    return checked


def _digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def _unique(pairs):
    result = {}
    for key, value in pairs:
        _require(key not in result, f'duplicate field: {key}')
        result[key] = value
    return result


def _load(path):
    _require(path.is_file() and not path.is_symlink(), f'expected regular survey file: {path}')
    data = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=_unique)
    json.dumps(data, allow_nan=False)
    _require(isinstance(data, dict) and data.get('version') == 1, f'bad format: {path}')
    return data


def _publish(path, data, *, replace=False):
    """Publish complete files only. Never replace evidence or editorial decisions."""
    text = json.dumps(data, ensure_ascii=False, indent=2, allow_nan=False) + '\n'
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temp = Path(stream.name)
        try:
            stream.write(text.encode())
            stream.flush()
            if replace:
                temp.replace(path)
            else:
                os.link(temp, path)
        finally:
            temp.unlink(missing_ok=True)


def _dimensions(resolution):
    _require(re.fullmatch(r'[1-9]\d{2,3}x[1-9]\d{2,3}', resolution), 'expected WxH')
    width, height = map(int, resolution.split('x'))
    _require(320 <= width <= 7680 and 240 <= height <= 4320, 'invalid resolution')
    return width, height


def _png(path, resolution):
    """Validate the engine's non-interlaced RGBA8 images in bounded chunks."""
    width, height = _dimensions(resolution)
    stride = 1 + 4 * width
    remaining = height * stride
    header = struct.pack('>I4sIIBBBBB', 13, b'IHDR', width, height, 8, 6, 0, 0, 0)
    expected = b'\x89PNG\r\n\x1a\n' + header + struct.pack('>I', zlib.crc32(header[4:]))
    decoder = zlib.decompressobj()
    with path.open('rb') as image:
        _require(image.read(len(expected)) == expected, f'bad PNG format or size: {path}')
        while True:
            head = image.read(8)
            _require(len(head) == 8, f'truncated PNG: {path}')
            length, kind = struct.unpack('>I4s', head)
            _require(kind in (b'IDAT', b'IEND') or kind[:1].islower(), f'bad PNG chunk: {path}')
            crc = zlib.crc32(kind)
            unread = length
            while unread:
                data = image.read(min(65536, unread))
                _require(data, f'truncated PNG data: {path}')
                unread -= len(data)
                crc = zlib.crc32(data, crc)
                if kind != b'IDAT':
                    continue
                while data:
                    try:
                        block = decoder.decompress(data, 65536)
                    except zlib.error as exc:
                        raise ValueError(f'broken PNG: {path}') from exc
                    data = decoder.unconsumed_tail
                    _require(all(n <= 4 for n in block[remaining % stride::stride]),
                             f'bad PNG scanline: {path}')
                    remaining -= len(block)
                    _require(remaining >= 0 and not decoder.unused_data, f'excess PNG data: {path}')
            _require(image.read(4) == struct.pack('>I', crc), f'bad PNG checksum: {path}')
            if kind == b'IEND':
                _require(not length and not image.read(1) and not remaining and decoder.eof,
                         f'incomplete PNG: {path}')
                return


def _fields(path):
    return _unique(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)


def _expect(fields, expected, source):
    for key, value in expected.items():
        _require(fields.get(key) == str(value), f'{source}: {key} expected {value}, got {fields.get(key)}')


def _vector(text):
    xyz = [float(n) for n in text.split(',')]
    _require(len(xyz) == 3 and all(map(math.isfinite, xyz)), f'bad vector: {text}')
    return xyz


def _check_frame(report, camera, address):
    # CPU preflight verified the elevation against exactly this grid cell.
    # Reconstruct the engine float from the probe's nine significant digits.
    elevation = struct.unpack('f', struct.pack('f', camera['elevation']))[0]
    face, u, v, radial, altitude, sample, position = address.groups()
    _require([int(face), int(u), int(v)] == [camera[k] for k in ('face', 'u', 'v')],
             'surface address does not match the planned camera')
    _require(abs(float(altitude) - camera['altitude']) <= 1e-5 and
             abs(float(sample) - elevation) <= 1e-5 and
             int(radial) == math.floor(elevation + camera['altitude']),
             'engine and CPU terrain disagree at camera address')
    feet = _vector(position)
    eye = _vector(report['camera.position'])
    target = _vector(report['camera.target'])
    # The map coordinates and the 1024 m look target are stored as floats.
    # At the longitude seam a single float step can exceed three centimetres.
    yaw, pitch = camera['yaw'], camera['pitch']
    direction = (math.sin(yaw) * math.cos(pitch), math.sin(pitch), math.cos(yaw) * math.cos(pitch))
    _require(feet[1] == int(radial) and math.dist(_vector(report['player.position']), feet) < .01
             and math.dist(eye, (feet[0], feet[1] + 1.55, feet[2])) < .01
             and math.dist(eye, camera['position']) < .08, 'wrong player or camera position')
    _require(math.dist(target, camera['target']) < .12 and math.dist(
        target, [p + d * 1024 for p, d in zip(eye, direction)]) < .08,
        'wrong camera direction')
    _require(abs(float(report['camera.fov_y_degrees']) - camera['fov']) < .001,
             'wrong camera field of view')
    _require(abs(float(report['world.day_time']) - camera['time']) < .00001 and
             report['weather.phenomenon'].casefold() == camera['weather'].casefold(),
             'wrong time or weather')


def _events(log, seed, count):
    # Bind each capture to the preceding placement, never to timestamp order.
    lines = [line for line in log.read_text().splitlines() if line.startswith((
        'DEBUG_CONTROL terrain ', 'DEBUG_CONTROL world seed ', 'DEBUG_CONTROL start ',
        'DEBUG_CONTROL hud ', 'DEBUG_CONTROL surface address ',
        'DEBUG_CONTROL capture ', 'DEBUG_SCRIPT exit ', 'DEBUG_SCRIPT error'))]
    setup = ['DEBUG_CONTROL terrain selected=varied', f'DEBUG_CONTROL world seed selected={seed}',
             f'DEBUG_CONTROL start ok seed={seed}', 'DEBUG_CONTROL hud debug enabled=0',
             'DEBUG_CONTROL hud visible=0']
    _require(lines[:len(setup)] == setup and len(lines) == len(setup) + 2 * count + 1 and
             lines[-1] == 'DEBUG_SCRIPT exit code=0', f'wrong setup, capture count or DSL failure: {log}')
    for i in range(len(setup), len(lines) - 1, 2):
        address, capture = ADDRESS.fullmatch(lines[i]), CAPTURE.fullmatch(lines[i + 1])
        _require(address and capture, f'missing address or capture receipt: {log}')
        yield address, capture[1]


def _inspect(root, run, sites, plan, scene):
    seed = sites[0]['seed']
    resolution = plan['resolution']
    files = dict(manifest=run / 'manifest.txt', log=run / 'game.log', dsl=run / 'scene.dsl')
    manifest = _fields(files['manifest'])
    _expect(manifest, {'format': 'voxelcraft-run', 'format.version': 2, 'ok': 'true', 'status': 0,
                       'resolution': resolution, 'framebuffer': resolution,
                       'render_environment': 'hardware', 'window_mode': 'hidden',
                       'capture_count': len(sites), 'report_count': len(sites)}, run)
    _require(all(path.resolve() == path for path in files.values()), f'unexpected path: {run}')
    _require(files['dsl'].read_bytes() == scene.encode(), f'scene drift: {run}')
    renderer = manifest['renderer'].strip().casefold()
    _require(renderer not in ('', 'unknown') and not any(name in renderer for name in
             ('llvmpipe', 'softpipe', 'swrast', 'swiftshader', 'software rasterizer')),
             f'expected a hardware renderer: {run}')
    common = dict(seed=seed, renderer=manifest['renderer'], resolution=resolution,
                  binary_sha256=plan['binary_sha256'])
    for key, path in files.items():
        common[key] = path.relative_to(root).as_posix()
        common[key + '_sha256'] = _digest(path)
    events = _events(files['log'], seed, len(sites))
    records = []
    previous = 0
    for site, (address, stem) in zip(sites, events, strict=True):
        photo = run / 'screenshots' / (stem + '.png')
        report = photo.with_suffix('.txt')
        _require(photo.resolve() == photo and report.resolve() == report, f'unexpected path: {photo}')
        state = _fields(report)
        _expect(state, {'format': 'voxelcraft-screenshot-debug', 'format.version': 20,
                        'camera.light': 1, 'camera.fog': 0, 'camera.exposure': 0,
                        'chunks.frame_id': state['capture.frame_id'],
                        'coverage.cube.available': 'true', 'coverage.cube.active': 'true',
                        'coverage.cube.local_terrain_ready': 'true', 'coverage.cube.pending': 0,
                        'coverage.cube.missing': 0, 'coverage.cube.target_lod_missing_sections': 0,
                        'image.path': f'screenshots/{photo.name}', 'world.seed': seed,
                        'world.surface_id': 0, 'world.dimension': 'home',
                        'camera.photo': 'true', 'camera.inside_solid': 'false',
                        'camera.third_person': 'false', 'render.debug_mode': 'final',
                        'streaming.surface_ready': 'true', 'coverage.cube.visual_ready': 'true',
                        **{'render.coverage.' + key: 0 for key in ZERO}}, report)
        _require(int(state['coverage.cube.observation_sequence']) > 0 and
                 state['coverage.cube.observation_sequence'] == state['render.coverage.observation_sequence'],
                 f'unmatched terrain and render observations: {report}')
        # Published leaves include standby tiles handed over to local chunks.
        published = int(state['render.coverage.far_published'])
        draws = int(state['render.coverage.far_draws'])
        _require(int(state['render.coverage.far_patches']) > 0 and
                 0 < published <= int(state['render.coverage.far_resident']) and
                 0 <= draws <= published and (draws or int(state['render.coverage.main_drawn_sections']) > 0),
                 f'missing or inconsistent terrain: {report}')
        _require(int(state['capture.frame_id']) > previous, f'out-of-order frame: {report}')
        previous = int(state['capture.frame_id'])
        _check_frame(state, site['camera'], address)
        _png(photo, resolution)
        records.append(dict(common, id=site['id'], photo=photo.relative_to(root).as_posix(),
                            report=report.relative_to(root).as_posix(),
                            photo_sha256=_digest(photo), report_sha256=_digest(report)))
    return records


def _shortlist(root, ids):
    data = _load(root / 'manifest.json')
    choices = _unique((site['id'], site) for site in data['candidates'])
    wanted = list(ids or list(choices)[:6])
    _require(wanted and len(wanted) == len(set(wanted)), 'empty or duplicate camera shortlist')
    groups = {}
    for name in wanted:
        _require(name in choices and re.fullmatch(r'[A-Za-z0-9_-]+', name), f'invalid site: {name}')
        site = choices[name]
        folder = root / 'sites' / name
        for field, filename in [('scene', 'camera.dsl'), ('grid', 'terrain.csv')]:
            path = folder / filename
            _require(path.resolve() == path and site['files'][field] == path.relative_to(root).as_posix(),
                     f'{name}: unexpected {field} path')
        _require((folder / 'camera.dsl').read_bytes() == scene_text([site]).encode(),
                 f'{name}: camera DSL changed')
        _require(_digest(folder / 'terrain.csv') == site['sha256']['grid'], f'{name}: terrain changed')
        groups.setdefault(site['seed'], []).append(site)
    return groups.values()


def _shoot(folder, sites, scene, plan, binary, timeout):
    seed = sites[0]['seed']
    width, height = _dimensions(plan['resolution'])
    mode = 'preview' if width <= 1280 and height <= 720 else 'exclusive'
    stage = Path(tempfile.mkdtemp(prefix='take-', dir=folder))
    script = stage / 'batch.dsl'
    script.write_text(scene, encoding='utf-8')
    run = stage / 'run'
    command = ['./dev', 'gpu', 'run', '--mode', mode, '--label', f'survey-{seed}', '--',
               'scripts/run-scene.sh', '--binary', binary, '--scene-file', script,
               '--resolution', plan['resolution'], '--timeout', str(timeout),
               '--run-dir', run, '--no-trace']
    print(f'Survey seed {seed}, {len(sites)} sites, {mode}: {stage}', flush=True)
    # A cache is reusable for every site in the seed. Keep it out of the
    # player's home directory. No review or image processing holds the lease.
    with tempfile.TemporaryDirectory(dir=stage) as cache:
        result = subprocess.run(command, cwd=ROOT, env=dict(os.environ, XDG_CACHE_HOME=cache))
    _require(not result.returncode, f'capture failed ({result.returncode}), kept {stage}')
    _require(_digest(binary) == plan['binary_sha256'], f'game changed during recording: {stage}')
    return run


def _session(root, sites, plan, *, binary=None, timeout=None):
    scene = scene_text(sites)
    _require(len(scene.encode()) <= 1024 * 1024, 'session exceeds the DSL size limit')
    # A change to another seed's shortlist after a partial run must not
    # invalidate a finished world, or send it back to the GPU queue.
    request = dict(plan, ids=[s['id'] for s in sites])
    key = json.dumps([request, scene], sort_keys=True).encode()
    folder = root / 'live' / f"{sites[0]['seed']}-{hashlib.sha256(key).hexdigest()[:20]}"
    _require(folder.resolve() == folder, f'unexpected live path: {folder}')
    receipt = folder / 'take.json'
    _require(not receipt.is_symlink(), f'unexpected take link: {receipt}')
    if binary is not None and not receipt.exists():
        folder.mkdir(parents=True, exist_ok=True)
        run = _shoot(folder, sites, scene, plan, binary, timeout)
        photos = _inspect(root, run, sites, plan, scene)
        _publish(receipt, dict(version=1, take=run.parent.name, photographs=photos))
    else:
        saved = _load(receipt)
        _require(re.fullmatch(r'take-[a-z0-9_]+', saved['take']), 'invalid take name')
        run = folder / saved['take'] / 'run'
        _require(run.resolve() == run, 'invalid recording path')
        photos = _inspect(root, run, sites, plan, scene)
        _require(photos == saved['photographs'], f'modified take: {run}')
    return photos


def _recordings(root, plan, **options):
    _dimensions(plan['resolution'])
    _require(re.fullmatch('[0-9a-f]{64}', plan['binary_sha256']), 'invalid game hash')
    _require(plan['survey_sha256'] == _digest(root / 'manifest.json'), 'survey manifest changed')
    records = []
    for sites in _shortlist(root, plan['ids']):
        records.extend(_session(root, sites, plan, **options))
    _require(len({row['photo_sha256'] for row in records}) == len(records), 'duplicate frames')
    _require(plan['survey_sha256'] == _digest(root / 'manifest.json'), 'survey changed during capture')
    return dict(version=1, plan=plan, photographs=records)


def _identity(item):
    return {key: item[key] for key in ('id', 'photo', 'photo_sha256')}


@_evidence_errors
def capture(root: Path, *, binary: Path, resolution='1280x720', timeout=900, ids=()):
    """Record only selected sites. Restarting the same request rechecks finished seeds."""
    root = root.resolve()
    binary = binary.resolve(strict=True)
    _require(binary.is_file() and os.access(binary, os.X_OK), f'not executable: {binary}')
    _require(isinstance(timeout, int) and 1 <= timeout <= 3600, 'timeout must be 1..3600 seconds')
    _require(not (os.environ.get('CUBE_GPU_LEASE') or os.environ.get('CUBE_CPU_LEASE')),
             'run survey live outside CPU/GPU leases, it schedules each world separately')
    verified = verify(root)
    index = root / 'live.json'
    review = root / 'review.json'
    selected = root / 'photographs.json'
    for path in (index, review, selected):
        _require(not path.is_symlink(), f'unexpected survey link: {path}')
    _require(index.exists() or not (review.exists() or selected.exists()),
             'review or selection exists without a recording index')
    plan = dict(ids=list(ids or ()), resolution=resolution, binary_sha256=_digest(binary),
                survey_sha256=verified['manifest_sha256'])
    if index.exists():
        _require(_load(index)['plan'] == plan, 'different capture plan, use a fresh survey directory')
    live = _recordings(root, plan, binary=None if index.exists() else binary, timeout=timeout)
    if index.exists():
        _require(_load(index) == live, 'altered recording index')
    else:
        _publish(index, live)
    if not review.exists():
        _publish(review, dict(version=1, decisions=[dict(_identity(item), decision='pending',
                      reason='', title='') for item in live['photographs']]))
    print(f'Inspect {len(live["photographs"])} images and fill {review}')


def _reviewed(root):
    live = _load(root / 'live.json')
    _require(live == _recordings(root, live['plan']), 'recording index disagrees with captures')
    review = _load(root / 'review.json')
    decisions = _unique((row['id'], row) for row in review['decisions'])
    recorded = {item['id']: item for item in live['photographs']}
    _require(decisions.keys() == recorded.keys(), 'incomplete review')
    selected = []
    # Editors may reorder reviewed entries without changing the capture log.
    for name, decision in decisions.items():
        item = recorded[name]
        _require(_identity(decision) == _identity(item), f'{name}: review photo changed')
        title, reason = decision.get('title', ''), decision.get('reason')
        _require(isinstance(title, str) and isinstance(reason, str) and reason.strip() and
                 decision.get('decision') in ('select', 'reject'), f'{name}: pending or missing reason')
        if decision['decision'] == 'select':
            selected.append(dict(item, title=title.strip(), reason=reason.strip()))
    return dict(version=1, photographs=selected)


@_evidence_errors
def select(root: Path):
    """Recheck the raw engine output. An all-rejected batch produces no book entries."""
    root = root.resolve()
    verify(root)
    approved = _reviewed(root)
    path = root / 'photographs.json'
    _require(not path.is_symlink(), f'unexpected survey link: {path}')
    replace = path.exists()
    if replace:
        # Re-review may change order, decisions or prose. Existing image
        # records must still belong to this survey before replacing the file.
        previous = _load(path)
        recorded = {item['id']: item for item in _load(root / 'live.json')['photographs']}
        _require(previous.keys() == approved.keys() and isinstance(previous['photographs'], list),
                 f'unrelated selection file: {path}')
        for row in previous['photographs']:
            item = recorded.pop(row['id'], None)
            _require(item and row == dict(item, title=row['title'], reason=row['reason']),
                     f'unrelated selection entry: {path}')
    _publish(path, approved, replace=replace)
    print(f"Accepted {len(approved['photographs'])} photographs")


@_evidence_errors
def verify_review(root: Path) -> dict:
    """Validate the published selection without starting the game or changing files."""
    root = root.resolve()
    approved = _reviewed(root)
    _require(approved == _load(root / 'photographs.json'), 'selection changed, rerun review')
    return approved
