import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

from . import affected, artifacts, batch, cpu_queue, debug_view, dsl, editor, gpu_queue, jobs, report, world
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


def survey_tests(args):
    # Use the normal module archives for every probe, including a fresh checkout.
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'WAYLAND_SOCKET', 'PROBE_ADDRESS_INDEX',
                'PROBE_BODY_ID', 'PROBE_ALLOW_UNVERIFIED'):
        env.pop(key, None)
    for command in (['make', 'modules'], ['make', 'test-probe-tool'],
                    [sys.executable, '-B', 'tests/test_terrain_preview.py'],
                    [sys.executable, '-B', '-m', 'unittest', 'discover', '-s', 'tests',
                     '-p', 'test_survey*.py']):
        subprocess.run(command, cwd=ROOT, env=env, check=True)


def leaf(group, name, help_text, fn):
    sub = group.add_parser(name, help=help_text, description=help_text)
    sub.set_defaults(fn=fn)
    return sub


def run_options(p):
    p.add_argument('--resolution', metavar='WxH')
    p.add_argument('--simulate', '--debug-simulate', action='store_true',
                   help='仅运行游戏模拟，无需窗口或 GPU')
    p.add_argument('--chunk-workers', choices=['auto', *'12345678'], help='区块生成线程数')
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
    debug_view.configure(top, leaf)
    gpu_queue.configure(top, leaf)
    cpu_queue.configure(top, leaf)
    overview = leaf(top, 'jobs', '查看 CPU 和 GPU 队列、等待原因与当前系统余量', jobs.show)
    overview.add_argument('--json', action='store_true')
    scene = top.add_parser('scene', help='场景运行与对照').add_subparsers(dest='action', required=True)
    listing = leaf(scene, 'list', '查询内置场景', lambda a: subprocess.call([RUNNER, '--list', a.filter]))
    listing.add_argument('filter', nargs='?', default='')
    run = leaf(scene, 'run', '在隔离目录中回放内置场景或 DSL 文件', lambda a: run_scene(a, a.scene)[0])
    run.add_argument('scene')
    run.add_argument('--interactive', action='store_true')
    run_options(run)
    many = leaf(scene, 'batch', '串行回放，保存每次尝试与 JSON 汇总', batch.batch)
    many.add_argument('scenes', nargs='*')
    many.add_argument('--failed-from', type=Path, help='只取之前汇总中失败的场景名')
    many.add_argument('--retries', type=int, default=0)
    many.add_argument('-o', '--output')
    run_options(many)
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
    lookup = leaf(language, 'fields', '查询运行时字段和说明', editor.lookup)
    lookup.add_argument('query', nargs='?', default='')
    generate = leaf(language, 'editor', '生成独立的 VS Code 扩展目录', editor.generate)
    generate.add_argument('-o', '--output', type=Path, help='新的扩展目录')
    store = top.add_parser('artifacts', help='管理隔离回放目录').add_subparsers(dest='action', required=True)
    leaf(store, 'list', '列出回放状态、大小和时间', artifacts.manage)
    clean = leaf(store, 'clean', '预览可清理的已完成回放，保留存档与未知文件', artifacts.manage)
    clean.add_argument('--days', type=int, required=True, help='保留最近 N 天的回放')
    clean.add_argument('--apply', action='store_true', help='删除符合条件的回放')
    coord = leaf(top, 'coord', '查询方块所在区块、方向与跨面邻居', world.run)
    for name in ('face', 'u', 'v'):
        coord.add_argument(name, type=int)
    coord.add_argument('radial', type=int, nargs='?', default=0)
    coord.add_argument('--body', type=int, default=0)
    save = top.add_parser('save', help='只读检查 V32 存档').add_subparsers(dest='action', required=True)
    inspect = leaf(save, 'inspect', '解析拓扑、玩家和编辑记录，其余内容仅计算摘要', world.run)
    inspect.add_argument('path', type=Path, nargs='?', default=ROOT / 'voxelcraft_save.txt')
    inspect.add_argument('--edits', action='store_true')
    diff = leaf(save, 'diff', '按字段、编辑地址和剩余内容摘要比较 V32 存档', world.run)
    diff.add_argument('path', type=Path)
    diff.add_argument('other', type=Path)
    test = top.add_parser('test', help='选择和运行测试').add_subparsers(dest='action', required=True)
    leaf(test, 'survey', '构建模块并在无显示环境中检查探针、地形预览与勘探工具', survey_tests)
    select = leaf(test, 'affected', '根据工作区或仓库相对路径推荐测试，仅打印命令', affected.affected)
    select.add_argument('paths', nargs='*')
    select.add_argument('--since', metavar='REF')
    select.add_argument('--limit', type=int, default=5, help='每个源文件的定向测试上限')
    return p


def main():
    args = parser().parse_args()
    try:
        return args.fn(args)
    except BrokenPipeError:
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f'dev: {error}', file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 130
