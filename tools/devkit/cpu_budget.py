"""Linux CPU and memory admission for simulation and survey jobs. No GPU probes."""
from dataclasses import dataclass
import os
from pathlib import Path
from time import monotonic


_PROC = Path('/proc')
_CGROUP = Path('/sys/fs/cgroup')
_MIB = 1 << 20


def _counter(path, name):
    for line in path.read_text().splitlines():
        if line.startswith(name + ' '):
            return int(line.split()[1])
    raise ValueError(f'{path.name} 缺少 {name}')


def _pressure(path):
    line = path.read_text().splitlines()[0]
    if not line.startswith('some '):
        raise ValueError(f'{path.name} 无压力计数')
    return int(line.split('total=')[1])


def _groups():
    # A child can say "max" while a parent limits the entire slice. A cgroup
    # namespace may also expose the current group as the mount root.
    for line in (_PROC / 'self/cgroup').read_text().splitlines():
        if line.startswith('0::/'):
            relative = Path(line[3:]).relative_to('/')
            if '..' in relative.parts:
                raise ValueError('无法定位当前 cgroup')
            return [_CGROUP / part for part in (relative, *relative.parents)]
    raise ValueError('需要 cgroup v2')


@dataclass
class _Reading:
    time: float
    ticks: dict
    quotas: dict
    memory: int
    group_memory: int
    cpu_pressure: tuple
    memory_pressure: tuple
    swap: int


def _read():
    allowed = os.sched_getaffinity(0)
    ticks = {}
    for line in (_PROC / 'stat').read_text().splitlines():
        if not line.startswith('cpu'):
            break
        key, *fields = line.split()
        if key != 'cpu' and (cpu := int(key[3:])) in allowed:
            # Guest time already contributes to user/nice. Count I/O wait as busy.
            ticks[cpu] = (sum(map(int, fields[:8])), int(fields[3]))
    if not ticks or ticks.keys() != allowed:
        raise ValueError('CPU 掩码变动')
    memory = _counter(_PROC / 'meminfo', 'MemAvailable:') // 1024
    pages = [int(line.split()[1]) for line in (_PROC / 'vmstat').read_text().splitlines()
             if line.startswith(('pswpin ', 'pswpout '))]
    if len(pages) != 2:
        raise ValueError('缺少换页计数')
    swap = sum(pages) * os.sysconf('SC_PAGE_SIZE')
    quotas = {}
    group_memory = memory
    groups = _groups()
    for group in groups:
        # The hierarchy root and subtrees without a controller have no limit file.
        cpu_max = group / 'cpu.max'
        if cpu_max.exists():
            quota, period = cpu_max.read_text().split()
            if quota != 'max':
                quotas[group] = (int(quota) / int(period), _counter(group / 'cpu.stat', 'usage_usec'))
        for filename in ('memory.max', 'memory.high'):
            limit = group / filename
            if limit.exists() and (text := limit.read_text().strip()) != 'max':
                maximum = int(text) // _MIB
                current = (int((group / 'memory.current').read_text()) + _MIB - 1) // _MIB
                group_memory = min(group_memory, maximum - current - min(512, maximum // 10))

    def pressure(name):
        return _pressure(_PROC / 'pressure' / name), _pressure(groups[0] / (name + '.pressure'))

    return _Reading(monotonic(), ticks, quotas, memory, group_memory,
                    pressure('cpu'), pressure('memory'), swap)


def _delta(first, last):
    if last < first:
        raise ValueError('资源计数器重置')
    return last - first


def _measure(a, b):
    elapsed = b.time - a.time
    idle = {}
    for cpu, (total, free) in b.ticks.items():
        old_total, old_free = a.ticks[cpu]
        fraction = _delta(old_free, free) / max(1, _delta(old_total, total))
        idle[str(cpu)] = min(1.0, fraction)
    capacity, available = len(idle), sum(idle.values())
    for group, (cap, used) in b.quotas.items():
        if cap <= 0 or cap != a.quotas[group][0]:
            raise ValueError('CPU 配额变动')
        capacity = min(capacity, cap)
        available = min(available, cap - _delta(a.quotas[group][1], used) / (elapsed * 1e6))

    def percent(before, after):
        return max(_delta(x, y) for x, y in zip(before, after)) / (elapsed * 10000)

    return dict(timestamp=b.time, cpu_idle=idle, cpu_free=max(0, available), cpu_capacity=capacity,
                mem_available_mib=b.memory, ram_budget_mib=max(0, min(b.memory - 512, b.group_memory)),
                cpu_psi_pct=percent(a.cpu_pressure, b.cpu_pressure),
                memory_psi_pct=percent(a.memory_pressure, b.memory_pressure),
                swap_mib_s=_delta(a.swap, b.swap) / (elapsed * _MIB))


def core_budget(capacity):
    return max(1, min(8, int(capacity * 0.30)))


def _reason(sample, request, active):
    # Reserve all active jobs even if they have not allocated their working sets
    # yet. The conservative overlap with live usage is deliberate.
    reserved = sum(j['cores'] for j in active)
    memory = sum(j['ram_mib'] for j in active)
    cap = sample['cpu_capacity']
    limit = core_budget(cap)
    sample.update(reserved_cores=reserved, reserved_mib=memory, core_budget=limit)
    if active and reserved + request['cores'] > limit:
        return f'并行额度 {limit} 核，已预留 {reserved} 核'
    needed = memory + request['ram_mib']
    if sample['ram_budget_mib'] < needed:
        return f'可分配内存 {sample["ram_budget_mib"]} MiB，含在途预约需 {needed} MiB'
    if sample['memory_psi_pct'] > (5 if active else 10):
        return f'内存压力 {sample["memory_psi_pct"]:.1f}%'
    if sample['swap_mib_s'] > (32 if active else 64):
        return f'系统换页 {sample["swap_mib_s"]:.1f} MiB/s'
    if sample['cpu_psi_pct'] > (25 if active else 50):
        return f'CPU 等待压力 {sample["cpu_psi_pct"]:.1f}%'
    # Let one task make progress even inside a fractional CPU quota.
    required = reserved + request['cores'] if active else min(request['cores'], cap * 0.65)
    if sample['cpu_free'] < required:
        return f'当前空闲 {sample["cpu_free"]:.2f} 核，需 {required:.2f} 核'
    return ''


class CpuBudget:
    """Sample outside the ticket lock. Admit only after revalidating active jobs."""

    def __init__(self):
        self.sample = self._previous = None

    def check(self, request, active):
        self.sample = None
        a = self._previous
        try:
            b = _read()
            if a and 0 <= b.time - a.time < 0.2:
                return '等待 CPU 采样间隔'
            self._previous = b
            if (not a or not 0.2 <= b.time - a.time <= 2 or a.ticks.keys() != b.ticks.keys()
                    or a.quotas.keys() != b.quotas.keys()):
                return '采集 CPU 与内存余量'
            self.sample = _measure(a, b)
        except (OSError, ValueError, IndexError, ZeroDivisionError) as error:
            self._previous = None
            return f'无法读取 CPU 或内存余量，稍后重试 ({error})'
        return _reason(self.sample, request, active)
