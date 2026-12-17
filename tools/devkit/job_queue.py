"""Local FIFO metadata. Only readers, writers and admission decisions hold the gate."""
from contextlib import contextmanager, ExitStack
import fcntl
import json
import os
import tempfile
from time import monotonic


def private_folder(folder, *, create=True):
    if create:
        folder.mkdir(mode=0o700, exist_ok=True)
    try:
        info = folder.lstat()
    except FileNotFoundError:
        if create:
            raise
        return folder
    if folder.is_symlink() or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError(f'需要当前用户专属的队列目录 {folder}')
    return folder


@contextmanager
def _gate(folder):
    # Serialize admission and metadata only. Never run the game or sample
    # telemetry while holding this lock.
    with (folder / 'gate').open('ab') as stream:
        fcntl.flock(stream, fcntl.LOCK_EX)
        yield


def _try(stream, mode):
    try:
        fcntl.flock(stream, mode | fcntl.LOCK_NB)
        return True
    except BlockingIOError:
        return False


def peek(folder, *, sample_fields=(), **fields):
    """Read existing metadata only. Return immediately if a writer holds the gate."""
    try:
        gate = (folder / 'gate').open('rb')
    except FileNotFoundError:
        return []
    with gate:
        if not _try(gate, fcntl.LOCK_SH):
            raise ValueError('队列正在更新，请重试')
        rows = _rows(folder, prune=False)
    fields.update(pid=int, label=str, reason=str, submitted=(int, float), started=(int, float, type(None)))
    for row in rows:
        if not isinstance(row, dict) or any(k not in row or not isinstance(row[k], t) for k, t in fields.items()):
            raise ValueError('活动任务票据不完整')
        # A missing admission estimate never invalidates a live job.
        sample = row.get('sample')
        if not isinstance(sample, dict) or not all(isinstance(sample.get(k), (int, float))
                                                   for k in ('timestamp', *sample_fields)):
            row.pop('sample', None)
    return sorted(rows, key=lambda j: j['submitted'])


def _jobs(folder):
    return sorted(_rows(folder, prune=True), key=lambda j: j['submitted'])


def _rows(folder, *, prune):
    # A ticket is live while its file description is locked. PID recycling,
    # concurrent threads and an interrupted exec need no special handling.
    rows = []
    for path in folder.glob('*.job'):
        with path.open('r') as stream:
            if _try(stream, fcntl.LOCK_EX if prune else fcntl.LOCK_SH):
                if prune:
                    path.unlink()
            else:
                rows.append(json.load(stream))
    return rows


def _write(ticket, row):
    ticket.seek(0)
    json.dump(row, ticket)
    ticket.truncate()
    ticket.flush()


@contextmanager
def ticket_for(folder, **request):
    with ExitStack() as owner:
        with _gate(folder):
            ticket = owner.enter_context(tempfile.NamedTemporaryFile(mode='w+', dir=folder,
                                                                     suffix='.job', delete=False))
            fcntl.flock(ticket, fcntl.LOCK_EX)
            row = dict(pid=os.getpid(), submitted=monotonic(), started=None, reason='准备排队', **request)
            _write(ticket, row)
        yield ticket, row


def summarize(jobs):
    """Format private copies of the rows and return their latest cached sample."""
    now = monotonic()
    samples = []
    for job in jobs:
        started = job.pop('started')
        job['state'] = 'running' if started else 'waiting'
        job['wait_ms'] = round(((started or now) - job.pop('submitted')) * 1000, 3)
        job['run_ms'] = round((now - started) * 1000, 3) if started else 0
        if sample := job.pop('sample', None):
            samples.append(sample)
    latest = max(samples, key=lambda s: s['timestamp'], default=None)
    if latest:
        latest['age_ms'] = round((now - latest.pop('timestamp')) * 1000, 3)
    return latest
