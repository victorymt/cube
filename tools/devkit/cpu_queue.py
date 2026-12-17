"""Cooperative Linux CPU queue for foreground simulations and terrain surveys."""
import argparse
import json
import math
import os
from pathlib import Path
import sys
from time import monotonic, sleep

from .cpu_budget import CpuBudget
from .gpu_queue import check_inherited_lock, lock_path
from .job_queue import _gate, _jobs, _write, peek, private_folder, summarize, ticket_for


# Short flights and terrain probes peaked around 68 and 24 MiB. Allow for
# larger scenes and the wrappers. Only CPU affinity is enforced.
_PROFILES = {'simulate': (3, 768), 'survey': (1, 128)}


def _folder(queue, *, create=True):
    path = Path(queue or os.environ.get('CUBE_CPU_QUEUE') or f'/tmp/voxelcraft-cpu-{os.getuid()}')
    # A custom directory may contain unrelated .job files or a GPU queue.
    root = private_folder(path, create=create).resolve()
    return private_folder(root / '.voxelcraft-cpu-tickets', create=create)


def snapshot(queue=None, *, read_only=False):
    folder = _folder(queue, create=not read_only)
    if read_only:
        jobs = peek(folder, profile=str, cores=int, cpus=list, ram_mib=int)
    else:
        with _gate(folder):
            jobs = _jobs(folder)
    return dict(queue=str(folder.parent), jobs=jobs, sample=summarize(jobs))


def _assign(allowed, cores, active, sample):
    used = {cpu for job in active for cpu in job['cpus']}
    idle = (sample or {}).get('cpu_idle', {})
    free = sorted(allowed - used, key=lambda cpu: (idle.get(str(cpu), 0), cpu), reverse=True)
    return free[:cores] if len(free) >= cores else []


def _turn(row, jobs):
    if next(job for job in jobs if not job['started'])['submitted'] != row['submitted']:
        return '等候队首任务', []
    active = [job for job in jobs if job['started']]
    if len(active) >= 4:
        return '已有四项 CPU 任务在运行', []
    return '', active


def _acquire(folder, ticket, row, allowed, timeout):
    budget = CpuBudget()
    deadline = row['submitted'] + timeout
    while True:
        with _gate(folder):
            if timeout and monotonic() >= deadline:
                break
            reason, active = _turn(row, _jobs(folder))
            if reason and reason != row['reason']:
                row.update(reason=reason)
                _write(ticket, row)
        if not reason:
            # Only the FIFO head samples. It may race a departing job, so
            # check the reservations again before granting its CPU mask.
            reason = budget.check(row, active)
            with _gate(folder):
                if _turn(row, _jobs(folder)) != ('', active):
                    reason = '正在复核 CPU 预约'
                if timeout and monotonic() >= deadline:
                    break
                if not reason:
                    cpus = _assign(allowed, row['cores'], active, budget.sample)
                    if cpus:
                        row.update(started=monotonic(), cpus=cpus)
                    else:
                        reason = '等待可绑定的空闲逻辑核'
                row.update(reason=reason, sample=budget.sample)
                _write(ticket, row)
                if not reason:
                    return round((row['started'] - row['submitted']) * 1000, 3)
        remaining = deadline - monotonic()
        if remaining <= 0:
            break
        sleep(min(0.25, remaining))
    raise TimeoutError(f'CPU 排队超时，{row["label"]}，{row["reason"]}')


def _run(args):
    if len(args.argv) < 2 or args.argv[0] != '--':
        raise ValueError('请用 -- 指定前台命令')
    if os.environ.get('CUBE_CPU_LEASE') or os.environ.get('CUBE_GPU_LEASE'):
        raise ValueError('已持有 CPU 或 GPU 预约，请勿嵌套排队')
    check_inherited_lock(lock_path())
    label = args.label if args.label is not None else Path(args.argv[1]).name
    if not label.strip() or len(label) > 80 or not label.isprintable():
        raise ValueError('请指定 1 到 80 字符的任务名称')
    if not math.isfinite(args.wait_timeout) or args.wait_timeout < 0:
        raise ValueError('CPU 排队超时须为非负有限秒数')
    allowed = os.sched_getaffinity(0)
    cores, ram = _PROFILES[args.profile]
    cores = min(cores, max(1, len(allowed) // 2))
    workers = str(max(1, cores - 1))
    folder = _folder(args.queue)
    with ticket_for(folder, profile=args.profile, label=label, cores=cores,
                    ram_mib=ram, cpus=[]) as (ticket, row):
        try:
            wait_ms = _acquire(folder, ticket, row, allowed, args.wait_timeout)
        except TimeoutError as error:
            print(f'dev: {error}', file=sys.stderr)
            return 124
        os.nice(max(0, 10 - os.nice(0)))
        os.sched_setaffinity(0, row['cpus'])
        if os.sched_getaffinity(0) != set(row['cpus']):
            raise ValueError('可用 CPU 已变动，请重新申请')
        os.set_inheritable(ticket.fileno(), True)
        env = dict(os.environ, CUBE_CPU_QUEUE=str(folder.parent), CUBE_CPU_LEASE=args.profile,
                   CUBE_CPU_WAIT_MS=str(wait_ms), CUBE_CPU_FD=str(ticket.fileno()),
                   CUBE_CPU_CORES=str(cores), CUBE_CPU_WORKERS=workers,
                   OMP_NUM_THREADS=workers, OPENBLAS_NUM_THREADS=workers, MKL_NUM_THREADS=workers)
        os.execvpe(args.argv[1], args.argv[1:], env)


def _status(args):
    data = snapshot(args.queue)
    if args.json:
        print(json.dumps(data, ensure_ascii=False))
        return
    print(data['queue'])
    for job in data['jobs']:
        print(('{pid:7} {profile:8} {state:8} {cores} 核 {ram_mib} MiB '
               '等待 {wait_ms:.0f} ms 运行 {run_ms:.0f} ms  {label} {reason}').format(**job))


def configure(top, leaf):
    sub = top.add_parser('cpu', help='无窗口模拟与离线勘探排队').add_subparsers(required=True)
    status = leaf(sub, 'status', '查看任务、预约与等待原因', _status)
    status.add_argument('--json', action='store_true')
    run = leaf(sub, 'run', '以低优先级启动前台命令，请保留继承的文件描述符', _run)
    for parser in (status, run):
        parser.add_argument('--queue', type=Path, help='当前用户专属队列目录，默认读取 CUBE_CPU_QUEUE')
    run.add_argument('--profile', choices=_PROFILES, default='simulate', help='默认 simulate')
    run.add_argument('--label', help='排队任务名称，默认取程序名')
    run.add_argument('--wait-timeout', type=float, default=300,
                     help='仅限制排队秒数，默认 300，需至少 0.2 秒采样，超时返回 124')
    run.add_argument('argv', nargs=argparse.REMAINDER, metavar='-- COMMAND ...')
