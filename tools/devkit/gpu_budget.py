"""Resource checks for GPU admission, outside the metadata lock."""
import os
from pathlib import Path
import re
import subprocess
from time import monotonic


# The 720p preview runs used up to ~2.6 GiB RSS and ~1.8 GiB of video
# memory. Keep room for the desktop and an active job that is still loading.
# These are admission thresholds, not memory limits or a promise of safety.
_PREVIEW_MIB = (3584, 3072)
_STARTUP_MIB = (6144, 5120)


class VramUnavailable(ValueError):
    """No unambiguous single-device memory reading was available."""


def _query_gpu(fields, timeout=0.4):
    return subprocess.check_output(
        ['nvidia-smi', '--query-gpu=' + fields, '--format=csv,noheader,nounits'],
        stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, timeout=timeout, text=True).strip()


def free_vram_mib(remaining):
    """A large exclusive capture needs only a single free-memory reading."""
    try:
        output = _query_gpu('memory.free', min(0.4, remaining))
        if re.fullmatch('[0-9]+', output):
            return int(output)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise VramUnavailable('无法通过 nvidia-smi 读取空闲显存') from error
    raise VramUnavailable('需要 nvidia-smi 返回单张显卡的可用显存')


def _read_sample():
    # Query the whole device, including allocations and work outside this
    # queue. Multiple GPUs are ambiguous without the renderer's device ID.
    gpu = re.fullmatch(r'(\d+), *(\d+)', _query_gpu('memory.free,utilization.gpu'))
    if not gpu or int(gpu[2]) > 100:
        raise ValueError('expected one GPU')
    mem = re.search(r'^MemAvailable: +(\d+) kB$', Path('/proc/meminfo').read_text(), re.M)
    psi = re.search(r'^some .* total=(\d+)$', Path('/proc/pressure/memory').read_text(), re.M)
    pages = dict(re.findall(r'^(pswpin|pswpout) (\d+)$', Path('/proc/vmstat').read_text(), re.M))
    if not mem or not psi or len(pages) != 2:
        raise ValueError('missing memory counters')
    return dict(timestamp=monotonic(), gpu_busy_pct=int(gpu[2]), vram_free_mib=int(gpu[1]),
                mem_available_mib=int(mem[1]) // 1024, memory_stall_us=int(psi[1]),
                swap_bytes=sum(map(int, pages.values())) * os.sysconf('SC_PAGE_SIZE'))


def _reason(now, previous, age):
    ram, vram = _STARTUP_MIB if age < 8 else _PREVIEW_MIB
    if now['mem_available_mib'] < ram:
        return f'可用内存 {now["mem_available_mib"]} MiB，需 {ram} MiB'
    if now['vram_free_mib'] < vram:
        return f'空闲显存 {now["vram_free_mib"]} MiB，需 {vram} MiB'
    if now['gpu_busy_pct'] >= 65:
        return f'GPU 使用率 {now["gpu_busy_pct"]}%'
    if previous is not None:
        dt = now['timestamp'] - previous['timestamp']
        stall = now['memory_stall_us'] - previous['memory_stall_us']
        swapped = now['swap_bytes'] - previous['swap_bytes']
        if dt <= 0 or stall < 0 or swapped < 0:
            return '系统计数器已重置'
        if stall > 20_000 * dt:
            return '内存压力超过 2%'
        if swapped > (32 << 20) * dt:
            return '系统换页超过 32 MiB/s'
        if any(previous[key] - now[key] > 256 * dt for key in ('vram_free_mib', 'mem_available_mib')):
            return '内存或显存正在快速分配'
    return ''


class Budget:
    """One per queued ticket. Only the head probes while one preview is running."""

    def __init__(self):
        self.sample = None
        self._started = None
        self._next = 0
        self._reason = ''
        self._good = 0

    def check(self, started: float) -> str:
        """Pass the running lease's monotonic start. Empty means admit now."""
        now = monotonic()
        if started != self._started:
            self._started = started
            self.sample = None
            self._next = self._good = 0
        if now - started < 2.5:
            return '首个预览启动中'
        if now < self._next:
            return self._reason
        previous = self.sample
        try:
            self.sample = _read_sample()
            self._next = self.sample['timestamp'] + 0.5
        except (OSError, ValueError, subprocess.SubprocessError):
            self.sample = None
            self._good = 0
            self._next = monotonic() + 5
            self._reason = '无法确认单卡负载和内存余量，等待串行运行'
            return self._reason
        if previous and self.sample['timestamp'] - previous['timestamp'] > 2:
            previous = None
            self._good = 0
        self._reason = _reason(self.sample, previous, now - started)
        if self._reason:
            self._good = 0
        else:
            self._good += 1
            if self._good < 3:
                self._reason = f'核对资源余量 {self._good}/3'
        return self._reason
