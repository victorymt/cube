#!/usr/bin/env python3
"""Scout Homeworld on the CPU and deliver a small selection for real photography."""
import argparse
from contextlib import ExitStack
import csv
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

import rank
import sample


SOURCES = {'grid': 'terrain.csv', 'probe': 'probe.log', 'anchor': 'anchor.dsl'}
OUTPUTS = {'scene': 'camera.dsl', 'map': 'terrain.svg', 'profile': 'profile.svg'}


def _hash(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def _same(left, right):
    # JSON must distinguish e.g. false from 0, even in a nested request.
    return json.dumps(left, sort_keys=True) == json.dumps(right, sort_keys=True)


def _read(path):
    def unique(fields):
        result = dict(fields)
        if len(fields) != len(result):
            raise ValueError(f'duplicate field in {path}')
        return result

    if path.is_symlink() or not path.is_file():
        raise ValueError(f'expected a regular survey file {path}')
    data = json.loads(path.read_text(encoding='utf8'), object_pairs_hook=unique)
    if not isinstance(data, dict):
        raise ValueError(f'expected a JSON object in {path}')
    return data


def _save(path, data):
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        pending = Path(tmp)/path.name
        pending.write_text(json.dumps(data, ensure_ascii=False, allow_nan=False, indent=2) + '\n',
                           encoding='utf8')
        pending.replace(path)


def plan(args):
    seeds = sorted(n or sample.DEFAULT_SEED for n in (args.seed or [0, 1234]))
    faces = sorted(args.face or range(6))
    if (len(seeds) > 64 or len(seeds) != len(set(seeds))
            or not 1 <= seeds[0] <= seeds[-1] <= 0xffffffff):
        raise ValueError('expected 1..64 distinct unsigned 32-bit seeds (0 selects the default)')
    if len(faces) != len(set(faces)) or not 0 <= faces[0] <= faces[-1] <= 5:
        raise ValueError('expected distinct cube faces in 0..5')
    if not 1 <= args.keep <= args.refine <= 128:
        raise ValueError('expected 1 <= keep <= refine <= 128')
    if not 1 <= args.radius <= 96 or not 1 <= args.coarse_radius <= 96:
        raise ValueError('radii must be in 1..96')
    coarse_step = args.coarse_step
    if coarse_step is None:
        coarse_step = min(65535, sample.FACE_SIZE//(2*args.coarse_radius+1))
    for radius, step in [(args.coarse_radius, coarse_step), (args.radius, args.step)]:
        if not 1 <= step <= 65535 or radius*step > sample.FACE_SIZE//2:
            raise ValueError('step must be 1..65535 with radius * step at most half a face')
    if args.coarse_radius * coarse_step == sample.FACE_SIZE//2:
        raise ValueError('coarse grid must stay within the requested face')
    coarse_count = len(seeds)*len(faces)*(2*args.coarse_radius+1)**2
    columns = coarse_count + args.refine*(2*args.radius+1)**2
    if not 1 <= args.max_columns <= 1_000_000 or columns > args.max_columns:
        raise ValueError(f'scan needs up to {columns} columns, set --max-columns in 1..1000000')
    parameters = dict(coarse_radius=args.coarse_radius, coarse_step=coarse_step,
                      radius=args.radius, step=args.step, refine=args.refine, keep=args.keep,
                      coarse_columns=coarse_count, column_limit=columns)
    return dict(version=1, seeds=seeds, faces=faces, parameters=parameters)


def _sources(folder):
    paths = {key: folder/name for key, name in SOURCES.items()}
    if any(path.is_symlink() or not path.is_file() for path in paths.values()):
        raise ValueError(f'expected regular survey evidence in {folder}')
    return paths


def _grid(folder, binary, source, fingerprint, seed, face, u, v, radius, step, *, coarse=False,
          audit=False):
    """Only trust a completed grid tied to this executable, scene and exact request."""
    from verify import check_probe
    if folder.resolve() != folder:
        raise ValueError(f'unexpected survey directory {folder}')
    request = [seed, face, u, v, radius, step]
    receipt = folder/'receipt.json'
    completed = receipt.exists()
    if audit and not completed:
        raise ValueError(f'missing survey receipt in {folder}')
    proof = _read(receipt) if completed else None
    if source is not None:
        original = source/folder.parent.name/folder.name
        if original.resolve() != original or not (original/'receipt.json').is_file():
            raise ValueError(f'no verified source grid in {original}')
        paths = _sources(original)
        saved = _read(original/'receipt.json')
        if completed:
            if (not _same(proof, saved)
                    or saved.get('sha256') != {k: _hash(p) for k, p in paths.items()}):
                raise ValueError(f'changed survey evidence in {original}')
        else:
            proof = saved
            folder.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=folder) as tmp:
                for path in paths.values():
                    pending = Path(tmp)/path.name
                    shutil.copyfile(path, pending)
                    pending.replace(folder/path.name)
    elif not completed:
        sample.sample(folder, *request, coarse=coarse)
        if _hash(binary) != fingerprint:
            raise ValueError('terrain probe changed while sampling, rerun with stable modules')
    paths = _sources(folder)
    hashes = {key: _hash(path) for key, path in paths.items()}
    record = dict(version=1, probe_sha256=fingerprint, request=request, coarse=coarse, sha256=hashes)
    if proof is not None and not _same(proof, record):
        raise ValueError(f'changed survey evidence in {folder}, use a new output directory')
    check_probe(paths, dict(seed=seed, face=face, u=u, v=v, radius=radius, step=step), coarse=coarse)
    rows = sample.read_grid(folder/'terrain.csv')
    sample.validate_grid(rows, *request, coarse=coarse)
    if not completed:
        _save(receipt, record)
    if not audit:
        print('cached' if proof else 'sampled', folder.parent.name, folder.name, len(rows), flush=True)
    return rows, hashes


def _measure(root, binary, source, spec, audit):
    p = spec['parameters']
    centre = sample.FACE_SIZE//2
    choices = []
    coarse = []
    for seed in spec['seeds']:
        for face in spec['faces']:
            folder = root/'coarse'/f's{seed}-f{face}'
            rows, hashes = _grid(folder, binary, source, spec['probe_sha256'], seed, face,
                                 centre, centre, p['coarse_radius'], p['coarse_step'],
                                 coarse=True, audit=audit)
            leads = rank.prospects(rows)
            for item in leads:
                item['source'] = folder.relative_to(root).as_posix()
            choices.extend(leads)
            coarse.append(dict(seed=seed, face=face, directory=folder.relative_to(root).as_posix(),
                               sha256=hashes, prospects=len(leads)))
            del rows
    # The CSV carries true XYZ positions. Keep a minimum chord between sites
    # on the same world even if their addresses belong to different faces.
    shortlist = rank.shortlist(choices, p['refine'], 2*p['radius']*p['step'])
    sites = []
    for item in shortlist:
        rows, hashes = _grid(root/'sites'/item['id'], binary, source, spec['probe_sha256'],
                             item['seed'], item['face'], item['u'], item['v'], p['radius'], p['step'],
                             audit=audit)
        site = rank.describe(rows)
        site.update(radius=p['radius'], step=p['step'], sha256=hashes,
                    coarse={key: item[key] for key in ('source', 'du', 'dv', 'category', 'score')})
        sites.append(site)
        del rows
    return coarse, sites


def _prepare(root, site, order, published):
    import maps
    import photography
    folder = root/'sites'/site['id']
    if published is not None and site['id'] in published:
        # verify() already rebuilt the camera, DSL and maps for each published
        # site. Reuse only those fields and recompute selection and priority.
        previous = published[site['id']]
        site.update(rank=order, camera=previous['camera'], files=previous['files'])
        site['sha256'].update({key: previous['sha256'][key] for key in OUTPUTS})
        return None
    if _hash(folder/'terrain.csv') != site['sha256']['grid']:
        raise ValueError(f'fine grid changed before camera planning in {folder}')
    rows = sample.read_grid(folder/'terrain.csv')
    try:
        site['camera'] = photography.plan_camera(site, rows)
    except photography.NoViewError as error:
        return str(error)
    if published is not None:
        raise ValueError(f'camera shortlist changed at {site["id"]}')
    site['rank'] = order
    site['files'] = {key: (folder/name).relative_to(root).as_posix()
                     for key, name in (SOURCES | OUTPUTS).items()}
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        stage = Path(tmp)
        os.link(folder/'terrain.csv', stage/'terrain.csv')
        photography.write_scene(stage/'camera.dsl', site)
        maps.render_maps(stage, site, rows)
        for name in OUTPUTS.values():
            previous = folder/name
            if (not previous.is_symlink() and previous.exists()
                    and (not previous.is_file() or _hash(previous) != _hash(stage/name))):
                raise ValueError(f'changed output after interruption: {previous}')
        for name in OUTPUTS.values():
            (stage/name).replace(folder/name)
    site['sha256'].update({key: _hash(folder/name) for key, name in OUTPUTS.items()})
    return None


def _select(root, sites, keep, published):
    selected, rejected = [], {}
    remaining = list(sites)
    while remaining and len(selected) < keep:
        winner = rank.choose(remaining, selected)
        remaining.remove(winner)
        reason = _prepare(root, winner, len(selected)+1, published)
        if reason is not None:
            rejected[winner['id']] = reason
        else:
            selected.append(winner)
    path = root/'ranking.csv'
    ranking = _ranking(sites, rejected)
    if published is None:
        with tempfile.TemporaryDirectory(dir=root) as tmp:
            pending = Path(tmp)/path.name
            pending.write_bytes(ranking)
            pending.replace(path)
    elif path.is_symlink() or not path.is_file() or path.read_bytes() != ranking:
        raise ValueError('ranking.csv differs from the measured survey')
    if not selected:
        raise ValueError('no camera candidates, inspect ranking.csv and adjust the grid in a new directory')
    return selected, len(rejected)


def _ranking(sites, rejected):
    with io.StringIO(newline='') as stream:
        table = csv.writer(stream)
        table.writerow(['id', 'category', 'score', 'visible_relief', 'coarse_category',
                        'coarse_score', 'priority', 'status', 'reason'])
        for s in sorted(sites, key=lambda c: (-c['score'], c['id'])):
            status = 'planned' if 'rank' in s else 'blocked' if s['id'] in rejected else 'reserve'
            table.writerow([s['id'], s['category'], s['score'], s['metrics']['visible_relief'],
                            s['coarse']['category'], s['coarse']['score'], s.get('rank', ''), status,
                            rejected.get(s['id'], '')])
        return stream.getvalue().encode('utf8')


def _reuse(source, keep):
    """Revalidate the old plan before importing any cached data or path."""
    saved = _read(source/'plan.json')
    try:
        p = saved['parameters']
        fingerprint = saved['probe_sha256']
        seeds, faces = saved['seeds'], saved['faces']
        if (type(saved['version']) is not int or not isinstance(p, dict)
                or not isinstance(seeds, list) or not isinstance(faces, list)
                or not all(type(n) is int for n in (*seeds, *faces, *p.values()))
                or not re.fullmatch('[0-9a-f]{64}', fingerprint)):
            raise ValueError('invalid source survey plan')
        args = argparse.Namespace(seed=seeds, face=faces, max_columns=1_000_000, **p)
        expected = dict(plan(args), probe_sha256=fingerprint)
    except (AttributeError, KeyError, TypeError) as error:
        raise ValueError('invalid source survey plan') from error
    if expected != saved:
        raise ValueError('invalid source survey plan')
    if keep is not None:
        args.keep = keep
    return dict(plan(args), probe_sha256=fingerprint)


def scan(root, spec, source=None):
    """Run with one probe at a time, retaining one full sample grid at a time."""
    import verify
    binary = None
    if source is None:
        binary = sample.build_probe()
        spec = dict(spec, probe_sha256=_hash(binary))
    request, manifest = root/'plan.json', root/'manifest.json'
    published = None
    if request.exists():
        if not _same(_read(request), spec):
            raise ValueError('different scan parameters or terrain binary, use a new output directory')
        if manifest.exists():
            proof = verify.verify(root)
            saved = _read(manifest)
            published = {s['id']: s for s in saved['candidates']}
    else:
        if any(root.iterdir()):
            raise ValueError('choose an empty output directory or an existing survey plan')
        _save(request, spec)
    coarse, sites = _measure(root, binary, source, spec, published is not None)
    selected, blocked = _select(root, sites, spec['parameters']['keep'], published)
    summary = dict(prospects=sum(c['prospects'] for c in coarse), refined=len(sites),
                   blocked=blocked, selected=len(selected),
                   columns=spec['parameters']['coarse_columns'] + sum((2*s['radius']+1)**2 for s in sites))
    record = dict(spec, summary=summary, coarse=coarse, candidates=selected)
    if published is not None:
        if not _same(record, saved):
            raise ValueError('manifest differs from the measured survey')
        return proof
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        pending = Path(tmp)/manifest.name
        _save(pending, record)
        proof = verify.verify(root, manifest=pending)
        pending.replace(manifest)
    return proof


def _parser():
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest='action', required=True)
    def command(name, help_text):
        parser = commands.add_parser(name, help=help_text)
        parser.add_argument('--out', type=Path, required=True, help='survey directory')
        return parser
    survey = command('scan', 'sample terrain and plan cameras on the CPU')
    survey.add_argument('--seed', type=int, action='append', help='repeatable, defaults to 0 and 1234')
    survey.add_argument('--face', type=int, action='append', help='repeatable, defaults to all six faces')
    survey.add_argument('--coarse-radius', type=int, default=11, help='samples per side of centre (11)')
    survey.add_argument('--coarse-step', type=int, help='face cells per sample, default spans the face')
    survey.add_argument('--radius', type=int, default=20, help='fine samples per side of centre (20)')
    survey.add_argument('--step', type=int, default=128, help='fine spacing in face cells (128)')
    survey.add_argument('--refine', type=int, default=12, help='maximum fine grids (12)')
    survey.add_argument('--keep', type=int, default=6, help='maximum planned shots (6)')
    survey.add_argument('--max-columns', type=int, default=250000, help='column budget (250000)')
    survey.add_argument('--dry-run', action='store_true', help='print the budget without building or sampling')
    replay = command('replan', 'recompute cameras and maps from saved probes in a new directory')
    replay.add_argument('--source', type=Path, required=True, help='previous scan directory')
    replay.add_argument('--keep', type=int, help='maximum planned shots, default from source plan')
    live = command('live', 'send selected cameras to the GPU queue')
    live.add_argument('--id', action='append', default=[], help='repeatable site id, default first six')
    live.add_argument('--resolution', default='1280x720')
    live.add_argument('--binary', type=Path, default=sample.ROOT/'build/normal/voxelcraft')
    live.add_argument('--timeout', type=int, default=900)
    command('review', 'apply the completed review.json to real photographs')
    check = command('verify', 'check an existing survey offline')
    check.add_argument('--require-live', action='store_true')
    book = command('book', 'publish the verified offline atlas')
    book.add_argument('--html', type=Path, help='default <survey directory>/atlas.html')
    book.add_argument('--include', type=Path, action='append', default=[], metavar='DIR',
                      help='append a reviewed survey in order, repeatable')
    return cli


def _lock(stack, path, mode):
    descriptor = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    stack.callback(os.close, descriptor)
    try:
        fcntl.flock(descriptor, mode | fcntl.LOCK_NB)
    except BlockingIOError as error:
        raise ValueError(f'another survey is using {path}') from error


def run(args):
    root = args.out.resolve()
    if args.action == 'verify':
        import verify
        return verify.verify(root, require_live=args.require_live)
    source = None
    if args.action == 'replan':
        source = args.source.resolve(strict=True)
        if source == root or root.is_relative_to(source) or source.is_relative_to(root):
            raise ValueError('replan requires a separate output directory')
        spec = _reuse(source, args.keep)
        root.mkdir(parents=True, exist_ok=True)
    elif args.action == 'scan':
        spec = plan(args)
        if args.dry_run:
            return spec
        root.mkdir(parents=True, exist_ok=True)
    # A per-output lock prevents two agents from publishing conflicting results.
    with ExitStack() as locks:
        _lock(locks, root, fcntl.LOCK_EX)
        if args.action in ('scan', 'replan'):
            return scan(root, spec, source)
        if args.action == 'book':
            import book
            output = args.html or root/'atlas.html'
            include = tuple(path.resolve(strict=True) for path in args.include)
            if len({root, *include}) != len(include)+1:
                raise ValueError('duplicate survey directory')
            for path in include:
                if output.resolve().is_relative_to(path):
                    raise ValueError('cannot publish inside an included survey')
                _lock(locks, path, fcntl.LOCK_SH)
            book.build_book(root, output, include=include)
            print(output)
        else:
            import live
            if args.action == 'live':
                live.capture(root, binary=args.binary, resolution=args.resolution,
                             timeout=args.timeout, ids=args.id)
            else:
                live.select(root)


def main():
    cli = _parser()
    try:
        result = run(cli.parse_args())
        if result is not None:
            print(json.dumps(result, ensure_ascii=False, allow_nan=False, indent=2))
    except (ValueError, OSError, RuntimeError, subprocess.CalledProcessError, csv.Error) as error:
        cli.error(str(error))


if __name__ == '__main__':
    main()
