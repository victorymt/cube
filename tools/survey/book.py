"""Publish only verified, reviewed shots and their sampling evidence, offline."""
import base64
import csv
import gzip
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import tempfile
from xml.etree import ElementTree as ET

from maps import LAYER
from sample import FACE_SIZE


TEMPLATE = Path(__file__).with_suffix('.html')
SIGNATURE = b'<!doctype html>\n<!-- voxelcraft geography atlas v1 -->\n'
THEMES = dict(mountain='山地', ice='冰雪', coast='海岸', lake='湖盆', gorge='峡谷',
              island='悬岩', karst='洞厅', plain='平原')


def _read(root, filename, digest):
    path = (root / filename).resolve(strict=True)
    if not path.is_relative_to(root) or not path.is_file():
        raise ValueError(f'invalid atlas input: {filename}')
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f'atlas input changed after verification: {filename}')
    return data


def _transect(svg, site, kind, grid_hash):
    """Use the rendered plot geometry, never a second projection of the samples."""
    try:
        attrs = ET.fromstring(svg).attrib
        left, right, top, bottom = map(float, attrs['data-transect'].split())
        x, y, width, height = map(float, attrs['viewBox'].split())
    except (KeyError, ET.ParseError, ValueError) as exc:
        raise ValueError(f'{site}: invalid {kind} coordinates') from exc
    if (attrs.get('data-site') != site or attrs.get('data-kind') != kind or
            attrs.get('data-grid-sha256') != grid_hash or (x, y) != (0, 0) or
            not (0 <= left < right <= width and 0 <= top <= bottom <= height) or
            (kind == 'terrain') != (top == bottom)):
        raise ValueError(f'{site}: inconsistent {kind} transect')
    return [left/width, right/width, top/height, bottom/height]


def _columns(csv_bytes):
    with io.TextIOWrapper(io.BytesIO(csv_bytes), encoding='utf-8', newline='') as stream:
        for row in csv.DictReader(stream, strict=True):
            if row['section']:
                col = {k: int(row[k]) for k in ('face', 'u', 'v', 'du', 'ice_depth', 'ocean_depth')}
                yield dict(col, height=float(row['elevation']), section=row['section'],
                           water=float(row['water_level']) if row['water_level'] else None)


def _asset(stream, index, key, data):
    # Separate ASCII blocks keep full-resolution images out of the JSON parser.
    stream.write(f'<script id="{key}-{index}" type="application/octet-stream">'.encode())
    stream.write(base64.b64encode(data))
    stream.write(b'</script>\n')


def _plate(root, site, shot, index, stream):
    uid = site['id']
    if not re.fullmatch('[a-zA-Z0-9_-]+', uid) or site['seed'] != shot['seed']:
        raise ValueError(f'inconsistent shot: {uid}')
    files, hashes = site['files'], site['sha256']
    grid_hash = hashes['grid']
    grid = _read(root, files['grid'], grid_hash)
    columns = list(_columns(grid))
    if [c['du'] for c in columns] != [i*site['step'] for i in range(-site['radius'], site['radius']+1)]:
        raise ValueError(f'{uid}: incomplete A–B section')
    _asset(stream, index, 'grid', gzip.compress(grid, mtime=0))
    rects = {}
    for key, kind in (('map', 'terrain'), ('profile', 'profile')):
        svg = _read(root, files[key], hashes[key])
        rects[key] = _transect(svg, uid, kind, grid_hash)
        _asset(stream, index, key, svg)
    for key in ('photo', 'report', 'dsl'):
        _asset(stream, index, key, _read(root, shot[key], shot[key + '_sha256']))
    scene = _read(root, files['scene'], hashes['scene'])
    _asset(stream, index, 'scene', scene)
    camera = site['camera']
    view = {k: camera[k] for k in ('face', 'u', 'v', 'altitude', 'time', 'weather', 'fov',
                                   'arc_m', 'aim', 'ray_samples')}
    view.update(yaw=math.degrees(camera['yaw']), pitch=math.degrees(camera['pitch']))
    entry = {k: site[k] for k in ('id', 'rank', 'seed', 'face', 'u', 'v', 'score', 'step',
                                  'metrics', 'points')}
    entry.update((k, shot[k]) for k in ('renderer', 'binary_sha256', 'resolution', 'reason',
                                        'photo_sha256', 'report_sha256', 'dsl_sha256'))
    theme = THEMES[site['category']]
    return dict(entry, category=theme, title=shot.get('title') or f'{theme} {index+1:02d}',
                camera=view, columns=columns, rects=rects, grid_sha256=grid_hash,
                scene_sha256=hashes['scene'])


def _selection(root, proof):
    manifest = json.loads(_read(root, 'manifest.json', proof['manifest_sha256']))
    selected = json.loads(_read(root, 'photographs.json', proof['photographs_sha256']))['photographs']
    sites = {c['id']: c for c in manifest['candidates']}
    ids = [s['id'] for s in selected]
    if (not ids or len(ids) != len(set(ids)) or not set(ids) <= sites.keys() or
            len(ids) != proof['photographs'] or len(sites) != proof['candidates']):
        raise ValueError('expected a nonempty list of distinct, verified plates')
    return manifest, sites, selected


def _write(batches, stream):
    before, after = TEMPLATE.read_bytes().split(b'@@ATLAS_ASSETS@@')
    stream.write(SIGNATURE)
    stream.write(before)
    plates, sources, stations = [], [], []
    seeds, faces, seen = {}, {}, set()
    for batch, (root, proof) in enumerate(batches):
        manifest, sites, selected = _selection(root, proof)
        duplicate = seen.intersection(sites)
        if duplicate:
            raise ValueError(f'duplicate survey station: {min(duplicate)}')
        seen.update(sites)
        seeds.update(dict.fromkeys(manifest['seeds']))
        faces.update(dict.fromkeys(manifest['faces']))
        sources.append({k: proof[k] for k in ('manifest_sha256', 'photographs_sha256',
                                               'candidates', 'photographs')})
        # Share the locations of verified fine-grid centres, never unreviewed images.
        stations.extend({k: s[k] for k in ('id', 'seed', 'face', 'u', 'v')} for s in sites.values())
        for item in selected:
            plate = _plate(root, sites[item['id']], item, len(plates), stream)
            plates.append(dict(plate, batch=batch))
    catalog = dict(seeds=list(seeds), faces=list(faces), stations=stations,
                   face_size=FACE_SIZE, layers=LAYER, sources=sources, plates=plates)
    data = json.dumps(catalog, ensure_ascii=False, allow_nan=False, separators=(',', ':'))
    # Titles and field notes are editorial text. A literal </script> must stay text.
    stream.write(after.replace(b'@@ATLAS_CATALOG@@', data.replace('<', r'\u003c').encode('utf-8')))


def build_book(root: Path, output: Path, *, include: tuple[Path, ...] = ()) -> None:
    """Check the CPU and GPU evidence before atomically publishing a portable book."""
    from verify import verify
    if (output.suffix.lower() != '.html' or output.is_symlink() or
            output.resolve() == TEMPLATE.resolve()):
        raise ValueError(f'expected an HTML output file: {output}')
    replace = output.exists()
    if replace:
        with output.open('rb') as old:
            if old.read(len(SIGNATURE)) != SIGNATURE:
                raise ValueError(f'refusing to replace an unrelated file: {output}')
    roots = [path.resolve(strict=True) for path in (root, *include)]
    if len(set(roots)) != len(roots):
        raise ValueError('duplicate survey directory')
    if any(output.resolve().is_relative_to(path) for path in roots[1:]):
        raise ValueError('included survey directories are read-only')
    batches = [(path, verify(path, require_live=True)) for path in roots]
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp) / 'atlas.html'
        with stage.open('wb') as stream:
            _write(batches, stream)
        if replace:
            stage.replace(output)
        else:
            os.link(stage, output)  # Never overwrite another writer's first export.
