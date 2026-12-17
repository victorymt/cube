"""Audit a finished survey offline. Never rebuild, run, or repair its inputs."""
import hashlib
import json
import math
from pathlib import Path
import re
import stat
import struct

import maps
import photography
import rank
import sample


FILES = dict(grid='terrain.csv', anchor='anchor.dsl', probe='probe.log', scene='camera.dsl',
             map='terrain.svg', profile='profile.svg')


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def _float32(value):
    return struct.unpack('f', struct.pack('f', float(value)))[0]


def _same(a, b):
    # Python considers False == 0 and 1.0 == 1, including in nested dicts.
    return json.dumps(a, sort_keys=True) == json.dumps(b, sort_keys=True)


def _load(path):
    def unique(fields):
        obj = dict(fields)
        _require(len(obj) == len(fields), f'duplicate key in {path.name}')
        return obj

    _require(stat.S_ISREG(path.lstat().st_mode), f'expected regular file: {path.name}')
    data = path.read_bytes()
    doc = json.loads(data, object_pairs_hook=unique)
    json.dumps(doc, allow_nan=False)  # Also rejects overflowed literals such as 1e400.
    _require(type(doc['version']) is int and doc['version'] == 1, f'bad version: {path.name}')
    return doc, hashlib.sha256(data).hexdigest()


def _files(root, site):
    folder = root / 'sites' / site['id']
    result = {}
    for key, name in FILES.items():
        path = folder / name
        _require(site['files'][key] == path.relative_to(root).as_posix() and
                 path.resolve() == path and path.is_file(), f'unexpected {key} path')
        _require(hashlib.sha256(path.read_bytes()).hexdigest() == site['sha256'][key],
                 f'{key} SHA-256 mismatch')
        result[key] = path
    return result


def check_probe(paths, site, *, coarse=False):
    """Check the anchor and the engine's location proof for a sampled grid."""
    stage = 'coarse' if coarse else 'fine'
    face, u, v = (site[k] for k in ('face', 'u', 'v'))
    _require(paths['anchor'].read_bytes() == f'surface address {face} {u} {v} 0 0 0\n'.encode(),
             'anchor does not identify the centre column')
    lines = paths['probe'].read_text(encoding='utf-8').splitlines()

    def record(prefix):
        matches = [s[len(prefix):] for s in lines if s.startswith(prefix)]
        _require(len(matches) == 1, f'expected one {prefix.strip()} record')
        return matches[0].strip()

    # Logs retain the original absolute path even after archiving a run elsewhere.
    scene = record('probe: scene ')
    _require(scene.endswith('/anchor.dsl') and record('probe: finished ') == 'verified against ' + scene
             and lines[-1] == 'probe: finished verified against ' + scene
             and record('probe: derived ') == 'chunk agrees with the scene (centre column)',
             'missing centre column verification')
    _require(record('probe: body ') == '0 (from PROBE_BODY_ID)'
             and record('probe: declared ') == f'face={face} u={u} v={v} altitude=0.000 yaw=0.000 pitch=0.000'
             and record('probe: resolved chunk ').startswith(f'body=0 face={face} u={u//16} v={v//16} ')
             and record('survey: ') == f'stage={stage} face_size={sample.FACE_SIZE}',
             'probe address, chunk or stage mismatch')
    match = re.fullmatch(r'seed=(\d+) radius=(\d+) stride=(\d+) cube=(\d+) history=(\d+)',
                         record('terrain: '))
    _require(match and list(map(int, match.groups()[:3])) ==
             [site[k] for k in ('seed', 'radius', 'step')], 'probe parameters mismatch')
    return int(match[4]), int(match[5])


def _position(row):
    # Audit the reported address of each engine sample, including those on
    # adjacent faces. Do not project du/dv across an edge or assume metric cells.
    size = sample.FACE_SIZE
    s, t = ((2*int(row[k]) + 1)/size - 1 for k in ('u', 'v'))
    direction = ((1, -t, -s), (-1, -t, s), (s, 1, t), (s, -1, -t),
                 (s, -t, 1), (-s, -t, -1))[int(row['face'])]
    # SurfaceCellCenter is at radial + 0.5. SURFACE_RADIUS_BLOCKS is a float.
    scale = (_float32(size*4/math.tau) + .5) / math.hypot(*direction)
    xyz = tuple(float(row[k]) for k in 'xyz')
    _require(math.dist(xyz, [x*scale for x in direction]) < 1e-6,
             f"cell centre mismatch at {row['du']},{row['dv']}")
    return xyz


def _layers(row):
    previous, rock, cavities = -16384, False, 0
    spans = row['layers'].split('|') if row['layers'] else ()
    _require(len(spans) <= 3, 'too many sparse layers')
    for span in spans:
        kind, lo, wet, hi = span.split(':')
        lo, wet, hi = int(lo), int(wet), int(hi)
        _require(previous < lo < hi <= 16384 and lo <= wet <= hi and
                 ((kind == 'C' and not rock) or (kind == 'R' and lo == wet)), 'invalid sparse layer')
        previous, rock = hi, kind == 'R'
        cavities += kind == 'C'
        yield kind, lo, wet, hi
    lower, shafts = int(row['lower_mask']), int(row['shaft_mask'])
    _require(not (lower >> cavities or shafts & ~lower), 'invalid sparse layer masks')


def _profile(row, layers, bed):
    parts = row['section'].split('|')
    _require(len(parts) > 1 and re.fullmatch(r'-?\d+', parts[-1]) and
             all(re.fullmatch(r'-?\d+:[ARWIL]', p) for p in parts[:-1]),
             'invalid section runs')
    starts = [int(p.split(':')[0]) for p in parts]
    kinds = [p.split(':')[1] for p in parts[:-1]]
    _require(all(a < b for a, b in zip(starts, starts[1:])) and
             all(a != b for a, b in zip(kinds, kinds[1:])),
             'invalid section runs')
    water = math.floor(max(_float32(row['sea_level']), _float32(row['water_level'] or '-16384')))
    _require(starts[-1] == max(bed+1, water+1, layers[-1][3] if layers else -16384),
             'section top disagrees with sampled elevation, water or rock')
    ground = {'Air': 'A', 'Water': 'W', 'Ice': 'I', 'Lava': 'L'}.get(row['ground'], 'R')
    _require(row['ground'] and any(a <= bed < b and k == ground
                                   for a, b, k in zip(starts, starts[1:], kinds)),
             'ground disagrees with sampled section')
    # Every sparse interval must agree with the separately sampled one-metre
    # section. Additional small caves outside these intervals are intentional.
    for kind, lo, wet, hi in layers:
        for a, b, wanted in ((lo, wet, 'W'), (wet, hi, 'R' if kind == 'R' else 'A')):
            _require(a == b or any(x <= a and b <= y and k == wanted
                                   for x, y, k in zip(starts, starts[1:], kinds)),
                     'sparse layer disagrees with sampled section')
    return starts[0]


def _grid(site, grid):
    sample.validate_grid(grid, *(site[k] for k in ('seed', 'face', 'u', 'v', 'radius', 'step')))
    side = 2*site['radius']+1
    heights = [_float32(row['elevation']) for row in grid]
    xyz = [_position(row) for row in grid]
    bottoms, lows = set(), []
    for i, row in enumerate(grid):
        u, v = site['u'] + int(row['du']), site['v'] + int(row['dv'])
        if 0 <= u < sample.FACE_SIZE and 0 <= v < sample.FACE_SIZE:
            _require([int(row[k]) for k in ('face', 'u', 'v')] == [site['face'], u, v],
                     'unexpected address within face')
        grade = 0.0
        for j in (i-side, i+side, i-1, i+1):
            if not 0 <= j < len(grid) or (abs(j-i) == 1 and j//side != i//side):
                continue
            run = math.dist(xyz[i], xyz[j])
            if run:
                grade = max(grade, abs(_float32(heights[i]-heights[j]))/run)
        _require(math.isclose(grade, float(row['grade']), rel_tol=1e-7, abs_tol=1e-9),
                 f"grade disagrees with chord lengths at {row['du']},{row['dv']}")
        layers = list(_layers(row))
        if row['section']:
            # Match lroundf, including exact negative half-metres.
            h = heights[i]
            bed = math.floor(h+.5) if h >= 0 else math.ceil(h-.5)
            lows.append(bed-128)
            if layers and layers[0][0] == 'C':
                lows.append(layers[0][1]-64)
            bottoms.add(_profile(row, layers, bed))
    _require(bottoms == {max(-16384, min(lows))}, 'section depth mismatch')
    for key, value in rank.describe(grid).items():
        _require(_same(site[key], value), f'{key} disagrees with the fine survey')


def _artifacts(site, grid, paths):
    camera = site['camera']
    _require(_same(camera, photography.plan_camera(site, grid)), 'camera plan mismatch')
    _require(paths['scene'].read_bytes() == photography.scene_text([site]).encode(), 'camera DSL mismatch')
    # Re-render both plates in memory. Metadata alone would miss a wrong cut
    # beneath a correct title or a marker left over from a previous camera.
    terrain, profile = maps.plates(site, grid, site['sha256']['grid'])
    for key, text in (('map', terrain), ('profile', profile)):
        _require(paths[key].read_bytes() == text.encode(), f'{key} does not match the grid')


def _check(root, require_live, manifest):
    if manifest is not None:
        _require(not require_live, 'only published manifests can be checked against photographs')
    else:
        manifest = root/'manifest.json'
    _require(manifest.resolve().is_relative_to(root) and not manifest.is_symlink(),
             'manifest must be a file in the survey root')
    data, digest = _load(manifest)
    plan = root/'plan.json'
    if plan.exists() or plan.is_symlink():
        saved, _ = _load(plan)
        keys = ('version', 'seeds', 'faces', 'parameters', 'probe_sha256')
        _require(_same(saved, {k: data[k] for k in keys}), 'manifest differs from survey plan')
    sites = {}
    generations = set()
    columns = profiles = 0
    for name, low, high in [('seeds', 1, 0xffffffff), ('faces', 0, 5)]:
        items = data[name]
        _require(isinstance(items, list) and items and
                 all(type(n) is int and low <= n <= high for n in items) and
                 len(items) == len(set(items)), f'invalid {name}')
    _require(data['candidates'], 'no surveyed candidates')
    for index, site in enumerate(data['candidates'], 1):
        name = site['id']
        _require(re.fullmatch(r'[a-zA-Z0-9_-]+', name) and name not in sites and
                 type(site['rank']) is int and site['rank'] == index and
                 site['seed'] > 0 and site['seed'] in data['seeds'] and site['face'] in data['faces'],
                 f'invalid or duplicate candidate {name}')
        try:
            paths = _files(root, site)
            generations.add(check_probe(paths, site))
            grid = sample.read_grid(paths['grid'])
            _grid(site, grid)
            _artifacts(site, grid, paths)
        except ValueError as exc:
            raise ValueError(f'{name}: {exc}') from exc
        sites[name] = site
        columns += len(grid)
        profiles += 2*site['radius']+1
        del grid
    _require(len(generations) == 1, 'mixed terrain generator versions')
    cube, history = generations.pop()
    summary = dict(version=1, candidates=len(sites), photographs=0, sample_columns=columns,
                   profile_columns=profiles, terrain_cube=cube, terrain_history=history,
                   manifest_sha256=digest)
    if require_live:
        import live
        selected, photo_digest = _load(root/'photographs.json')
        _require(_same(selected, live.verify_review(root)), 'selection differs from reviewed captures')
        photos = selected['photographs']
        _require(photos and len({p['id'] for p in photos}) == len(photos) and
                 all(p['id'] in sites and sites[p['id']]['seed'] == p['seed'] and p['reason'].strip()
                     for p in photos), 'empty, duplicate or unmatched photographs')
        summary.update(photographs=len(photos), photographs_sha256=photo_digest)
    return summary


def verify(root: Path, require_live: bool = False, *, manifest: Path | None = None) -> dict:
    """Audit a staged CPU manifest or the published evidence and reviewed GPU captures."""
    try:
        return _check(root.resolve(), require_live, manifest)
    except (AttributeError, KeyError, IndexError, TypeError, OverflowError) as exc:
        raise ValueError(f'malformed survey evidence: {exc}') from exc
