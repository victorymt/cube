import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

from . import dsl, report
from .common import ROOT, RUNNER, run_scene


def doctor(args):
    display = os.environ.get('WAYLAND_DISPLAY')
    socket = Path(os.environ.get('XDG_RUNTIME_DIR', '/')) / (display or '')
    checks = {cmd: shutil.which(cmd) for cmd in ['python3', 'cc', 'make', 'git', 'timeout', 'node']}
    binary = ROOT / 'build/normal/voxelcraft'
    checks['game'] = binary if os.access(binary, os.X_OK) else None
    checks['Wayland'] = socket if display and socket.is_socket() else None
    for name, value in checks.items():
        print(f'{name:12} {value or "缺失"}')
    print('实际渲染器请查看隐藏回放的 manifest.txt')
    return int(not all(checks.values()))


def leaf(group, name, help_text, fn):
    sub = group.add_parser(name, help=help_text, description=help_text)
    sub.set_defaults(fn=fn)
    return sub


def run_options(p):
    p.add_argument('--resolution', metavar='WxH')
    p.add_argument('--binary', type=Path)
    p.add_argument('--timeout', type=int)
    p.add_argument('--append-dsl')
    trace = p.add_mutually_exclusive_group()
    trace.add_argument('--trace-frames', action='store_true')
    trace.add_argument('--no-trace', action='store_true')


def parser():
    p = argparse.ArgumentParser(prog='./dev', description='Voxelcraft 开发工具')
    top = p.add_subparsers(dest='command', required=True)
    leaf(top, 'doctor', '检查构建与回放环境', doctor)
    scene = top.add_parser('scene', help='场景运行与对照').add_subparsers(dest='action', required=True)
    listing = leaf(scene, 'list', '查询内置场景', lambda a: subprocess.call([RUNNER, '--list', a.filter]))
    listing.add_argument('filter', nargs='?', default='')
    run = leaf(scene, 'run', '在隔离目录中回放内置场景或 DSL 文件', lambda a: run_scene(a, a.scene)[0])
    run.add_argument('scene')
    run.add_argument('--interactive', action='store_true')
    run_options(run)
    for group, name, text in [(scene, 'view', '查看单次回放'), (scene, 'diff', '对比两次回放'),
                              (top, 'trace', '查看 JSONL 时间线'), (top, 'repro', '打包调试产物')]:
        action = leaf(group, name, text, report.repro if name == 'repro' else report.report)
        if name == 'diff':
            action.add_argument('run')
            action.add_argument('other')
        else:
            action.add_argument('run', nargs='?', default='latest', help='运行目录或 latest')
        action.add_argument('-o', '--output', help='新建的输出文件')
    language = top.add_parser('dsl', help='DSL 工具').add_subparsers(dest='action', required=True)
    check = leaf(language, 'check', '离线检查场景或目录', dsl.check)
    check.add_argument('files', nargs='*', type=Path)
    return p


def main():
    args = parser().parse_args()
    try:
        return args.fn(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f'dev: {error}', file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 130
