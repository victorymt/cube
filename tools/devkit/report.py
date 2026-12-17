"""Read isolated game output. Never traverse the assets link."""
from base64 import b64encode
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

from .common import fields, output, resolve


def regular(path):
    return not path.is_symlink() and path.is_file()


def shots(root):
    folder = root / 'screenshots'
    if folder.is_symlink():
        return []
    return sorted(p for p in folder.glob('*') if p.suffix in ('.txt', '.png') and regular(p))


def read_run(root):
    manifest = root / 'manifest.txt'
    meta = fields(manifest) if regular(manifest) else {}
    captures = {}
    images = [] if meta.get('window_mode') == 'simulate' else shots(root)
    for p in images:
        entry = captures.setdefault(p.stem, {'name': p.stem, 'fields': {}})
        if p.suffix == '.png':
            entry['image'] = b64encode(p.read_bytes()).decode('ascii')
        else:
            entry['fields'] = fields(p)
    log = root / 'game.log'
    lines = []
    if regular(log):
        with log.open(errors='replace') as stream:
            lines = [line.rstrip() for line in stream if line.startswith(('DEBUG_', 'GAME_WINDOW', 'GAME_SIMULATE'))]
    source = root / 'scene.dsl'
    return dict(name=root.name, meta=meta, shots=list(captures.values()), log=lines,
                scene=source.read_text() if regular(source) else '')


def samples(path):
    rows = []
    with path.open() as stream:
        for n, line in enumerate(stream, 1):
            if not line.strip():
                continue
            try:
                data = json.loads(line)
                if not isinstance(data, dict):
                    raise ValueError('expected JSON object')
                if data.get('type') != 'sample':
                    continue
                if not isinstance(data.get('frame'), int):
                    raise ValueError('expected frame number')
                row = {}
                for key, value in data.items():
                    if isinstance(value, dict):
                        row.update({f'{key}.{k}': v for k, v in value.items()})
                    else:
                        row[key] = value
                if not (row.get('render.gpu_supported') and row.get('render.gpu_fresh')):
                    row.pop('render.gpu_world_ms', None)
                json.dumps(row, allow_nan=False)
                rows.append(row)
            except ValueError as exc:
                raise ValueError(f'{path}:{n}: {exc}') from exc
    if not rows:
        raise ValueError(f'{path}: no frame samples')
    return rows


def report(args):
    path = resolve(args.run)
    is_trace = args.command == 'trace'
    if path.is_file() and not is_trace:
        raise ValueError('expected run directory')
    root = path if path.is_dir() else path.parent
    first = read_run(root)
    second = None
    trace = []
    if is_trace:
        if path.is_dir() and first['meta'].get('trace_path') == '':
            raise ValueError(f'{root}: tracing disabled for this run')
        trace = samples(path if path.is_file() else root / 'trace.jsonl')
    elif args.action == 'diff':
        second = read_run(resolve(args.other))
        if not first['shots'] or not second['shots']:
            raise ValueError('diff requires captures from both runs')
    elif not any((first['shots'], first['log'], first['meta'], first['scene'])):
        raise ValueError(f'{root}: no run artifacts')
    data = json.dumps(dict(a=first, b=second, trace=trace), ensure_ascii=False).replace('<', r'\u003c')
    dest = output(args.output, 'trace.html' if is_trace else 'scene.html')
    template = Path(__file__).with_name('view.html').read_text()
    with dest.open('x') as f:
        f.write(template.replace('/*PAYLOAD*/', data))
    print(dest)


def repro(args):
    root = resolve(args.run)
    paths = [root / k for k in ['manifest.txt', 'scene.dsl', 'game.log']]
    if not regular(paths[0]) or not regular(paths[1]):
        raise ValueError('manifest.txt and scene.dsl are required')
    meta = fields(paths[0])
    if meta.get('format') != 'voxelcraft-run':
        raise ValueError('unexpected run format')
    dest = output(args.output, 'repro.zip')
    if meta.get('trace_path') != '':
        paths.append(root / 'trace.jsonl')
    if meta.get('window_mode') == 'simulate':
        replay = '--simulate /absolute/path/to/scene.dsl. Match --chunk-workers when recorded.'
    else:
        paths += [root / 'scene-perf.keyvalue', *shots(root)]
        replay = '/absolute/path/to/scene.dsl with --resolution WIDTHxHEIGHT. Use --interactive for a visible session.'
    files = [p for p in paths if regular(p)]
    with ZipFile(dest, 'x', ZIP_DEFLATED) as z:
        for p in files:
            z.write(p, p.relative_to(root))
        z.writestr('README.txt', 'Review scene.dsl and log paths before sharing. Saves, settings, plugins and assets '
                   'are excluded. Match git_head, window_mode, resolution and renderer in manifest.txt. '
                   f'From the matching checkout run ./dev scene run {replay}\n')
    print(dest)
