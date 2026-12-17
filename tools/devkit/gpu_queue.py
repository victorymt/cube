"""Local, cooperative GPU queue shared by all checkouts on this workstation."""
import argparse
from contextlib import contextmanager
from contextvars import ContextVar
from dataclasses import dataclass
import fcntl
import json
import math
import os
from pathlib import Path
import sys
from time import monotonic, sleep

from .gpu_budget import Budget
from .job_queue import _gate, _jobs, _try, _write, peek, private_folder, summarize, ticket_for


_MODES = {'exclusive': fcntl.LOCK_EX, 'preview': fcntl.LOCK_SH}
_inside = ContextVar('gpu_lease', default=False)


def lock_path(lock=None):
    return Path(lock or os.environ.get('CUBE_GPU_LOCK') or '/tmp/planet-gpu.lock').resolve()


def _paths(lock, *, create=True):
    path = lock_path(lock)
    return path, private_folder(path.with_name(path.name + '.queue'), create=create)


def check_inherited_lock(path):
    # A legacy `flock FILE ./dev ...` hands its locked descriptor to us.
    # A second open of FILE would conflict with our own parent indefinitely.
    try:
        target = path.stat()
        descriptors = list(Path('/proc/self/fdinfo').iterdir())
    except OSError:
        return
    for info in descriptors:
        try:
            fd = int(info.name)
            if (os.get_inheritable(fd) and os.path.samestat(target, os.fstat(fd))
                    and ' FLOCK ' in info.read_text()):
                raise ValueError('已继承同一 GPU 锁，请移除外层 flock')
        except OSError:
            continue  # A concurrent thread may have closed its descriptor.


def _legacy_locks(info, head_pid):
    # Exclude the one queue head that can sleep in flock alongside older scripts.
    key = f' {os.major(info.st_dev):02x}:{os.minor(info.st_dev):02x}:{info.st_ino} '
    try:
        with open('/proc/locks') as locks:
            matching = [line for line in locks if ' FLOCK ' in line and key in line]
            busy = any('-> FLOCK' not in line for line in matching)
            waiting = sum('-> FLOCK' in line and ' WRITE ' in line and line.split()[-4] != str(head_pid)
                          for line in matching)
            return busy, waiting
    except OSError:
        return None, None


def _legacy_waiting(stream, head_pid=None):
    return _legacy_locks(os.fstat(stream.fileno()), head_pid)[1]


def snapshot(lock=None, *, read_only=False):
    """Inspect the live queue without waking the game or querying the GPU."""
    path, folder = _paths(lock, create=not read_only)
    if read_only:
        jobs = peek(folder, mode=str, sample_fields=('gpu_busy_pct', 'vram_free_mib'))
        head = next((j['pid'] for j in jobs if not j['started']), None)
        try:
            busy, waiting = _legacy_locks(path.stat(), head)
        except FileNotFoundError:
            busy, waiting = False, 0
        legacy = busy and not any(j['started'] for j in jobs)
    else:
        with _gate(folder), path.open('ab') as gpu:
            jobs = _jobs(folder)
            legacy = not any(j['started'] for j in jobs) and not _try(gpu, fcntl.LOCK_EX)
            head = next((j['pid'] for j in jobs if not j['started']), None)
            waiting = _legacy_waiting(gpu, head)
    latest = summarize(jobs)
    return dict(lock=str(path), jobs=jobs, legacy_busy=legacy, legacy_waiting=waiting, sample=latest)


def _turn(row, jobs, gpu):
    """Return a wait reason and the active preview to assess, if any."""
    if next(j for j in jobs if not j['started'])['submitted'] != row['submitted']:
        return '等候队首任务', None
    running = [j for j in jobs if j['started']]
    if not running:
        return '', None
    if row['mode'] == 'exclusive' or running[0]['mode'] == 'exclusive':
        return '等待独占锁', None
    if len(running) >= 2:
        return '两个预览都在运行', None
    # If we cannot see blocked writers, bound the shared busy interval.
    waiting = _legacy_waiting(gpu)
    if waiting or (waiting is None and running[0]['follower']):
        return '等待共享锁释放', None
    return '', running[0]['started']


def _acquire(folder, ticket, row, gpu, timeout):
    deadline = math.inf if timeout is None else row['submitted'] + timeout
    budget = Budget()
    checked = None
    decision = ''
    first = True
    while True:
        join = False
        with _gate(folder):
            if not first and monotonic() >= deadline:
                raise TimeoutError(f'GPU 排队超时，{row["label"]}，{row["reason"]}')
            first = False
            reason, leader = _turn(row, _jobs(folder), gpu)
            if leader is not None and checked == leader:
                reason = decision
            if not reason and (leader is None or leader == checked):
                if _try(gpu, _MODES[row['mode']]):
                    if leader is None:
                        row.pop('sample', None)
                    row.update(started=monotonic(), follower=bool(leader), reason='')
                    _write(ticket, row)
                    return (row['started'] - row['submitted']) * 1000
                reason = '等待原有 GPU 锁'
                join = timeout is None and leader is None
            if reason and (row['reason'] != reason or checked is not None):
                row.update(reason=reason)
                _write(ticket, row)
        if join:
            # Only the first unbounded request with no active queue job can
            # join legacy waiters. Never hold the metadata gate while waiting.
            fcntl.flock(gpu, _MODES[row['mode']])
            continue
        remaining = deadline - monotonic()
        if remaining <= 0:
            raise TimeoutError(f'GPU 排队超时，{row["label"]}，{row["reason"]}')
        if leader is not None and checked != leader:
            decision = budget.check(leader)
            row['sample'] = budget.sample
            checked = leader
        else:
            checked = None
            sleep(min(0.15, remaining))


@dataclass(frozen=True)
class Lease:
    wait_ms: float
    fds: tuple[int, int]


@contextmanager
def lease(lock=None, *, mode='exclusive', label='GPU', timeout=None):
    """Acquire one foreground lease. A preview may overlap one other preview."""
    if os.environ.get('CUBE_CPU_LEASE'):
        raise ValueError('CPU 任务不能同时申请 GPU，请分别排队')
    if _inside.get() or os.environ.get('CUBE_GPU_LEASE'):
        raise ValueError('已持有 GPU 锁，请勿嵌套排队')
    if mode not in _MODES or not label.strip() or len(label) > 80 or not label.isprintable():
        raise ValueError('请指定有效模式和 1 到 80 字符的任务名称')
    if timeout is not None and (not math.isfinite(timeout) or timeout < 0):
        raise ValueError('GPU 排队超时须为非负有限秒数')
    path, folder = _paths(lock)
    check_inherited_lock(path)
    with ticket_for(folder, label=label, mode=mode) as (ticket, row), path.open('ab') as gpu:
        wait_ms = _acquire(folder, ticket, row, gpu, timeout)
        token = _inside.set(True)
        try:
            yield Lease(round(wait_ms, 3), (ticket.fileno(), gpu.fileno()))
        finally:
            _inside.reset(token)


def _run(args):
    if len(args.argv) < 2 or args.argv[0] != '--':
        raise ValueError('请用 -- 指定前台命令')
    label = args.label if args.label is not None else Path(args.argv[1]).name
    try:
        with lease(args.lock, mode=args.mode, label=label, timeout=args.wait_timeout) as job:
            # Keep the PID, signals and exit code of the actual command. Both
            # locks survive exec, including children which inherit these fds.
            for fd in job.fds:
                os.set_inheritable(fd, True)
            env = dict(os.environ, CUBE_GPU_LEASE=args.mode, CUBE_GPU_WAIT_MS=str(job.wait_ms))
            os.execvpe(args.argv[1], args.argv[1:], env)
    except TimeoutError as error:
        print(f'dev: {error}', file=sys.stderr)
        return 124


def _status(args):
    data = snapshot(args.lock)
    if args.json:
        print(json.dumps(data, ensure_ascii=False))
        return
    print(data['lock'], '原有锁占用' if data['legacy_busy'] else '', '原有独占等待', data['legacy_waiting'])
    for job in data['jobs']:
        print('{pid:7} {mode:10} {state:8} 等待 {wait_ms:.0f} ms 运行 {run_ms:.0f} ms  {label} {reason}'.format(**job))


def configure(top, leaf):
    sub = top.add_parser('gpu', help='本机 GPU 排队与资源调度').add_subparsers(required=True)
    status = leaf(sub, 'status', '查看正在运行和等待的任务', _status)
    status.add_argument('--json', action='store_true')
    run = leaf(sub, 'run', '按队列启动前台命令，命令须保留继承的锁描述符', _run)
    for parser in (status, run):
        parser.add_argument('--lock', type=Path, help='指定锁，默认 CUBE_GPU_LOCK 或 /tmp/planet-gpu.lock')
    run.add_argument('--mode', choices=_MODES, default='exclusive', help='默认独占，预览最多并行两路')
    run.add_argument('--label', help='排队任务名称，默认取程序名')
    run.add_argument('--wait-timeout', type=float, help='仅限制排队秒数，超时返回 124')
    run.add_argument('argv', nargs=argparse.REMAINDER, metavar='-- COMMAND ...')
