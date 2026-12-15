"""Manage only completed CLI runs with a known layout."""
import re
import shutil
import time

from .common import HOME, MARKER, RUNS, fields, runs
from .report import regular

FILES = {'.complete', 'manifest.txt', 'game.log', 'scene.dsl', 'voxelcraft_settings.cfg',
         'trace.jsonl', 'scene-perf.keyvalue'}
CAPTURE = re.compile(r'voxelcraft_\d{8}_\d{6}_\d+\.(png|txt)')


def inventory(folder):
    marker = folder / '.complete'
    manifest = folder / 'manifest.txt'
    if (folder.is_symlink() or not regular(marker) or marker.read_bytes() != MARKER
            or not regular(manifest)):
        return None
    meta = fields(manifest)
    if (meta.get('format') != 'voxelcraft-run' or meta.get('run_dir') != str(folder)
            or meta.get('ok') not in ('true', 'false')):
        return None
    size = 0
    protected = False
    for path in folder.iterdir():
        if path.name == 'assets' and path.is_symlink():
            continue
        if path.name == 'screenshots' and not path.is_symlink() and path.is_dir():
            for shot in path.iterdir():
                if regular(shot):
                    size += shot.stat().st_size
                if not regular(shot) or not CAPTURE.fullmatch(shot.name):
                    protected = True
        elif regular(path):
            size += path.stat().st_size
            if path.name not in FILES:
                protected = True
        else:
            protected = True
    return meta, size, marker.stat().st_mtime, protected


def manage(args):
    clean = args.action == 'clean'
    if HOME.is_symlink() or RUNS.is_symlink():
        raise ValueError('拒绝通过符号链接管理回放目录')
    if clean and args.days < 0:
        raise ValueError('--days must be nonnegative')
    now = time.time()
    total = count = 0
    for folder in runs():
        try:
            info = inventory(folder)
        except (OSError, UnicodeError) as exc:
            print(f'skip {folder} ({exc})')
            continue
        if not info:
            continue
        meta, size, finished, protected = info
        age = (now - finished) / 86400
        if clean and (protected or age < args.days):
            continue
        label = 'protected' if protected else 'managed'
        if clean:
            label = 'dry-run'
            if args.apply:
                shutil.rmtree(folder)
                label = 'removed'
        count += 1
        total += size
        status = 'pass' if meta['ok'] == 'true' else 'fail'
        print(f'{label:10} {size:10} B {age:6.1f}d {status} {meta.get("scene", "?")} {folder}')
    print(f'{count} runs, {total} bytes')
    if clean and not args.apply:
        print('仅预览，添加 --apply 才会删除')
