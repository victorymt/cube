import json
from pathlib import Path

from .common import fields, output, run_scene


def failed(path):
    doc = json.loads(path.read_text())
    if (not isinstance(doc, dict) or doc.get('format') != 'voxelcraft-batch-v1'
            or not isinstance(doc.get('results'), list)):
        raise ValueError('invalid batch report')
    scenes = []
    for item in doc['results']:
        if (not isinstance(item, dict) or not isinstance(item.get('scene'), str)
                or not item['scene'] or type(item.get('status')) is not int):
            raise ValueError('invalid batch result')
        if item['status']:
            scenes.append(item['scene'])
    return scenes


def batch(args):
    if not 0 <= args.retries <= 10:
        raise ValueError('retries must be 0..10')
    if not args.scenes and not args.failed_from:
        raise ValueError('请指定场景或 --failed-from')
    scenes = args.scenes + (failed(args.failed_from) if args.failed_from else [])
    if not scenes:
        print('没有需要重跑的场景')
        return 0
    dest = output(args.output, 'batch.json')
    results = []
    options = {k: getattr(args, k) for k in ('resolution', 'timeout', 'append_dsl', 'binary',
                                             'trace_frames', 'no_trace', 'retries')}
    if args.simulate:
        options['simulate'] = True
    if args.chunk_workers is not None:
        options['chunk_workers'] = args.chunk_workers
    with dest.open('x') as stream:
        for name in scenes:
            scene = str(Path(name).resolve()) if Path(name).is_file() else name
            attempts = []
            for i in range(args.retries + 1):
                print(f'[{len(results)+1}/{len(scenes)}] {scene} #{i+1}', flush=True)
                status, folder = run_scene(args, scene)
                manifest = folder / 'manifest.txt'
                reason = fields(manifest).get('failure') if manifest.is_file() else 'no manifest'
                attempts.append(dict(status=status, run=str(folder) if folder.exists() else None,
                                     failure=reason))
                if not status:
                    break
            results.append(dict(scene=scene, status=status, attempts=attempts))
        json.dump(dict(format='voxelcraft-batch-v1', options=options, results=results),
                  stream, default=str, indent=2, ensure_ascii=False)
    failures = sum(bool(r['status']) for r in results)
    print(f'{len(results)} scenes, {failures} failed\n{dest}')
    return int(bool(failures))
