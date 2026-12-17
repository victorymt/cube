"""One-shot view of the cooperative queues. Never wake a GPU or take a lease."""
from datetime import datetime
import json
from time import sleep

from . import cpu_budget, cpu_queue, gpu_queue


def _resources():
    # Sample before touching either queue. Admission samples can be minutes old.
    first = cpu_budget._read()
    sleep(.2)
    last = cpu_budget._read()
    if (last.time <= first.time or first.ticks.keys() != last.ticks.keys()
            or first.quotas.keys() != last.quotas.keys()):
        raise ValueError('CPU 掩码或配额变动，请重试')
    data = cpu_budget._measure(first, last)
    data.pop('timestamp')
    data.pop('cpu_idle')
    data['interval_ms'] = round((last.time - first.time) * 1000, 3)
    data['core_budget'] = cpu_budget.core_budget(data['cpu_capacity'])
    lines = (cpu_budget._PROC / 'meminfo').read_text().splitlines()
    swap = {k: int(v) for k, v, *_ in map(str.split, lines) if k in ('SwapTotal:', 'SwapFree:')}
    if len(swap) != 2:
        raise ValueError('缺少交换空间计数')
    data['swap_total_mib'] = swap['SwapTotal:'] // 1024
    data['swap_used_mib'] = (swap['SwapTotal:'] - swap['SwapFree:']) // 1024
    return data


def _queue(source):
    data = source.snapshot(read_only=True)
    waiting = 0
    active = []
    for job in data['jobs']:
        if job['state'] == 'waiting':
            waiting += 1
            job['position'] = waiting
        else:
            active.append(job)
    data.update(running=len(active), waiting=waiting)
    if source is cpu_queue:
        data.update(reserved_cores=sum(j['cores'] for j in active),
                    reserved_mib=sum(j['ram_mib'] for j in active))
    return data


def snapshot():
    result = {}
    for key, get in [('resources', _resources), ('gpu', lambda: _queue(gpu_queue)),
                     ('cpu', lambda: _queue(cpu_queue))]:
        try:
            result[key] = get()
        except (OSError, ValueError, IndexError, ZeroDivisionError) as error:
            result[key] = {'error': str(error)}
    result['observed_at'] = datetime.now().astimezone().isoformat(timespec='milliseconds')
    return result


def _duration(ms):
    return f'{ms:.0f} ms' if ms < 1000 else f'{ms / 1000:.1f} s'


def _print_queue(title, data):
    if 'error' in data:
        print(title, '读取失败', data['error'])
        return
    summary = '{running} 运行，{waiting} 等待'.format(**data)
    if title == 'CPU':
        extra = '已预约 {reserved_cores} 核、{reserved_mib} MiB'.format(**data)
    else:
        busy = {True: '占用', False: '未占用', None: '未知'}[data['legacy_busy']]
        waiting = data['legacy_waiting']
        extra = f'旧锁{busy}，旧独占等待 {waiting if waiting is not None else "未知"}'
    print(f'{title}  {summary}  {extra}')
    for job in data['jobs']:
        if job['state'] == 'running':
            state = '运行 ' + _duration(job['run_ms'])
        else:
            state = f'等待 #{job["position"]} {_duration(job["wait_ms"])}  {job["reason"]}'
        if title == 'CPU':
            cpus = ','.join(map(str, job['cpus']))
            placement = f'绑核 [{cpus}]' if cpus else f'申请 {job["cores"]} 核'
            detail = f'{job["profile"]}  {placement}  {job["ram_mib"]} MiB'
        else:
            detail = job['mode']
        print(f'  PID {job["pid"]}  {job["label"]}  {detail}  {state}')
    if title == 'GPU' and (sample := data['sample']):
        print(f'  GPU 缓存  {_duration(sample["age_ms"])} 前  负载 {sample["gpu_busy_pct"]}%  '
              f'空闲显存 {sample["vram_free_mib"]} MiB')


def show(args):
    data = snapshot()
    if args.json:
        print(json.dumps(data, ensure_ascii=False))
    else:
        print(data['observed_at'])
        _print_queue('GPU', data['gpu'])
        _print_queue('CPU', data['cpu'])
        r = data['resources']
        if 'error' in r:
            print('系统采样失败', r['error'])
        else:
            print(('当前任务组  空闲 {cpu_free:.1f}/{cpu_capacity:g} 核  并行预算 {core_budget} 核  '
                   '内存预算 {ram_budget_mib} MiB').format(**r))
            print(('系统采样 {interval_ms:.0f} ms  可用内存 {mem_available_mib} MiB  '
                   '交换已用 {swap_used_mib}/{swap_total_mib} MiB  换页 {swap_mib_s:.2f} MiB/s').format(**r))
    return 2 if any('error' in data[k] for k in ('gpu', 'cpu', 'resources')) else 0
