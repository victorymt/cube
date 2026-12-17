"""Linux CLI regression with independent workspaces, real locks and no GPU."""
import fcntl
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest


ROOT = Path(__file__).resolve().parents[1]
LIMIT = 12
# Gates keep jobs alive until the test has observed a specific queue state.
WORKER = """
import os, pathlib, sys, time
gate = pathlib.Path(sys.argv[1])
wait = float(os.environ['CUBE_GPU_WAIT_MS'])
assert wait >= 0
gate.with_suffix('.started').touch()
deadline = time.monotonic() + 45
while not gate.exists():
    if time.monotonic() > deadline:
        sys.exit(101)
    time.sleep(.02)
"""
BUDGET = """
from pathlib import Path
import os, time
def _query_gpu(fields, timeout):
    assert fields == 'memory.free'
    path = Path(os.environ['TEST_BUSY'])
    return path.read_text() if path.exists() else '6144'
class Budget:
    sample = None
    def check(self, started):
        time.sleep(float(os.environ.get('TEST_DELAY', '0')))
        return 'test budget' if Path(os.environ['TEST_BUSY']).exists() else ''
"""


class GpuQueueCli(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='gpu queue ')
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name).resolve()
        self.lock = self.folder / 'gpu.lock'
        self.busy = self.folder / 'budget'
        self.env = dict(os.environ, CUBE_GPU_LOCK=str(self.lock), TEST_BUSY=str(self.busy), TEST_DELAY='0')
        for key in ('CUBE_GPU_LEASE', 'CUBE_GPU_WAIT_MS', 'PYTHONPATH'):
            self.env.pop(key, None)
        self.workspaces = []
        for name in ('left', 'right'):
            workspace = self.folder / name
            self.workspaces.append(workspace)
            tools = workspace / 'tools/devkit'
            tools.mkdir(parents=True)
            shutil.copy(ROOT / 'dev', workspace)
            for module in (ROOT / 'tools/devkit').glob('*.py'):
                shutil.copy(module, tools)
            with (tools / 'gpu_budget.py').open('a') as module:
                module.write(BUDGET)

    @staticmethod
    def stop(job):
        if job.poll() is not None:
            return
        try:
            os.killpg(job.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        job.wait(timeout=LIMIT)

    def start(self, label, mode='preview', *, other=False, command=None, options=()):
        cmd = [sys.executable, '-B', 'dev', 'gpu', 'run', '--label', label, *options]
        if other:
            cmd += ['--lock', self.lock]
        if mode:
            cmd += ['--mode', mode]
        cmd += ['--', *(command or [sys.executable, '-c', WORKER, self.folder / label])]
        with (self.folder / f'{label}.log').open('wb') as log:
            job = subprocess.Popen(cmd, cwd=self.workspaces[other], env=self.env, start_new_session=True,
                                   stdout=log, stderr=subprocess.STDOUT)
        self.addCleanup(self.stop, job)
        return job

    def status(self):
        cmd = [sys.executable, '-B', 'dev', 'gpu', 'status', '--lock', self.lock, '--json']
        data = json.loads(subprocess.check_output(cmd, cwd=self.workspaces[1], env=self.env, timeout=LIMIT))
        self.assertEqual(data['lock'], str(self.lock))
        return data

    def expect(self, label, state='running', reason=None):
        deadline = time.monotonic() + LIMIT
        marker = self.folder / f'{label}.started'
        while True:
            data = self.status()
            row = next((j for j in data['jobs'] if j['label'] == label), {})
            if row.get('state') == state and (reason is None or reason == row['reason']):
                self.assertGreaterEqual(row['wait_ms'], 0)
                if state == 'waiting':
                    self.assertFalse(marker.exists(), data)
                    return row
                if marker.exists():
                    return row
            if time.monotonic() >= deadline:
                log = (self.folder / f'{label}.log').read_text()
                self.fail(f'{label} did not reach {state}: {data}\n{log}')
            time.sleep(.03)

    def finish(self, label, job):
        (self.folder / label).touch()
        self.assertEqual(job.wait(timeout=LIMIT), 0, (self.folder / f'{label}.log').read_text())

    def test_two_workspaces_share_two_slots_and_respect_exclusive_waiters(self):
        self.busy.touch()
        first = self.start('first')
        self.assertEqual(self.expect('first')['pid'], first.pid)
        second = self.start('second', other=True)
        self.expect('second', 'waiting', 'test budget')
        self.busy.unlink()
        self.assertEqual(self.expect('second')['pid'], second.pid)
        third = self.start('third')
        self.expect('third', 'waiting')
        benchmark = self.start('benchmark', mode=None)
        self.assertEqual(self.expect('benchmark', 'waiting')['mode'], 'exclusive')
        last = self.start('last', other=True)
        self.expect('last', 'waiting')
        self.finish('second', second)
        self.expect('third')
        self.finish('first', first)
        self.expect('last', 'waiting')
        self.finish('third', third)
        self.expect('benchmark')
        self.expect('last', 'waiting')
        self.finish('benchmark', benchmark)
        self.expect('last')
        self.finish('last', last)
        self.assertEqual(self.status()['jobs'], [])

    def test_legacy_flock_timeout_and_cancel(self):
        with self.lock.open('ab') as legacy:
            fcntl.flock(legacy, fcntl.LOCK_EX)
            timeout = self.start('timeout', options=['--wait-timeout', '1'])
            self.assertEqual(timeout.wait(timeout=LIMIT), 124)
            self.assertFalse((self.folder / 'timeout.started').exists())
            cancelled = self.start('cancel', 'exclusive')
            self.expect('cancel', 'waiting')
            self.assertTrue(self.status()['legacy_busy'])
            survivor = self.start('survivor', other=True)
            self.expect('survivor', 'waiting')
            cancelled.kill()
            cancelled.wait(timeout=LIMIT)
            self.assertEqual([j['label'] for j in self.status()['jobs']], ['survivor'])
        self.expect('survivor')
        with self.lock.open('ab') as legacy:
            with self.assertRaises(BlockingIOError):
                fcntl.flock(legacy, fcntl.LOCK_EX | fcntl.LOCK_NB)
        self.finish('survivor', survivor)

    def test_large_exclusive_waits_for_memory_and_unblocks_next_on_timeout(self):
        options = ['--min-free-vram-mib', '4096']
        self.busy.write_text('512')
        task = self.start('large', 'exclusive', options=options)
        self.expect('large', 'waiting', '空闲显存 512 MiB，需 4096 MiB')
        self.busy.unlink()
        self.assertEqual(self.expect('large')['vram_free_mib'], 6144)
        self.finish('large', task)

        self.busy.write_text('512')
        task = self.start('timeout', 'exclusive', options=[*options, '--wait-timeout', '1'])
        self.expect('timeout', 'waiting', '空闲显存 512 MiB，需 4096 MiB')
        other = self.start('next', other=True)
        self.expect('next', 'waiting')
        self.assertEqual(task.wait(timeout=LIMIT), 124)
        self.assertFalse((self.folder / 'timeout.started').exists())
        self.expect('next')
        self.finish('next', other)
        self.busy.write_text('N/A')
        failed = self.start('missing', 'exclusive', options=options, command=['/bin/true'])
        self.assertEqual(failed.wait(timeout=LIMIT), 2)
        self.assertIn('nvidia-smi', (self.folder / 'missing.log').read_text())
        self.assertEqual(self.status()['jobs'], [])

    @unittest.skipUnless(os.access('/proc/locks', os.R_OK), 'requires Linux lock visibility')
    def test_head_joins_kernel_waiters_without_blocking_status(self):
        # Observe the waiting lock, not an acquisition order Linux cannot guarantee.
        with self.lock.open('ab') as legacy:
            fcntl.flock(legacy, fcntl.LOCK_EX)
            inode = f':{os.fstat(legacy.fileno()).st_ino} '
            for mode, access in (('preview', 'READ'), ('exclusive', 'WRITE')):
                job = self.start(mode, mode)
                self.expect(mode, 'waiting')
                key = f' {access} {job.pid} '
                deadline = time.monotonic() + 2
                while not any('-> FLOCK' in line and key in line and inode in line
                              for line in Path('/proc/locks').read_text().splitlines()):
                    if time.monotonic() >= deadline:
                        self.fail(f'{mode} did not join the kernel wait queue')
                    time.sleep(.02)
                self.assertEqual(self.status()['legacy_waiting'], 0)
                job.send_signal(signal.SIGINT)
                self.assertEqual(job.wait(timeout=LIMIT), 130)
                self.assertEqual(self.status()['jobs'], [])

    def test_slow_probe_cannot_grant_an_expired_request(self):
        first = self.start('first')
        self.expect('first')
        self.env['TEST_DELAY'] = '0.40'
        second = self.start('slow', options=['--wait-timeout', '0.15'],
                            command=[sys.executable, '-c', 'raise SystemExit(19)'])
        self.assertEqual(second.wait(timeout=LIMIT), 124)
        self.finish('first', first)

    def test_legacy_writer_prevents_new_previews(self):
        first = self.start('first')
        self.expect('first')
        gate = self.folder / 'legacy'
        writer = subprocess.Popen(['flock', '-x', self.lock, sys.executable, '-c', WORKER, gate],
                                  env=dict(self.env, CUBE_GPU_WAIT_MS='0'), start_new_session=True)
        self.addCleanup(self.stop, writer)
        deadline = time.monotonic() + LIMIT
        while (waiting := self.status()['legacy_waiting']) != 1:
            if waiting is None:
                self.skipTest('cannot read /proc/locks')
            if time.monotonic() > deadline:
                self.fail('earlier flock(LOCK_EX) waiter not detected')
            time.sleep(.03)
        next_job = self.start('next', other=True)
        self.expect('next', 'waiting', '等待共享锁释放')
        self.finish('first', first)
        while not gate.with_suffix('.started').exists():
            if time.monotonic() > deadline:
                self.fail('earlier flock(LOCK_EX) failed to acquire the lock')
            time.sleep(.03)
        self.expect('next', 'waiting')
        gate.touch()
        self.assertEqual(writer.wait(timeout=LIMIT), 0)
        self.expect('next')
        self.finish('next', next_job)

    def test_six_simultaneous_preview_requests(self):
        # Queue all six behind a single real lock, then release them together.
        with self.lock.open('ab') as legacy:
            fcntl.flock(legacy, fcntl.LOCK_EX)
            jobs = {str(i): self.start(str(i), other=i % 2) for i in range(6)}
            for label in jobs:
                self.expect(label, 'waiting')
            order = [j['label'] for j in self.status()['jobs']]
            self.assertCountEqual(order, jobs)
        for i in range(0, len(order), 2):
            for label in order[i:i + 2]:
                self.expect(label)
            active = [j['label'] for j in self.status()['jobs'] if j['state'] == 'running']
            self.assertCountEqual(active, order[i:i + 2])
            for label in order[i:i + 2]:
                self.finish(label, jobs[label])

    def test_child_keeps_lease_after_shell_is_killed(self):
        args = ['/bin/sh', '-c', '"$@" & wait', 'shell', sys.executable, '-c', WORKER,
                self.folder / 'child']
        shell = self.start('child', mode='exclusive', command=args)
        self.expect('child')
        self.addCleanup((self.folder / 'child').touch)
        shell.kill()
        shell.wait(timeout=LIMIT)
        self.expect('child')
        next_job = self.start('next', other=True)
        self.expect('next', 'waiting')
        (self.folder / 'child').touch()
        self.expect('next')
        self.finish('next', next_job)
        self.assertEqual(self.status()['jobs'], [])

    def test_exit_signal_and_nested_command(self):
        job = self.start('error', command=[sys.executable, '-c', 'raise SystemExit(37)'])
        self.assertEqual(job.wait(timeout=LIMIT), 37)
        failed = self.start('missing', command=[self.folder / 'missing-program'])
        self.assertNotEqual(failed.wait(timeout=LIMIT), 0)
        nested = [sys.executable, '-B', self.workspaces[1] / 'dev', 'gpu', 'run',
                  '--wait-timeout', '1', '--', '/bin/true']
        outer = self.start('outer', mode='exclusive', command=nested)
        self.assertEqual(outer.wait(timeout=LIMIT), 2)
        killed = self.start('killed')
        self.expect('killed')
        killed.kill()
        self.assertEqual(killed.wait(timeout=LIMIT), -signal.SIGKILL)
        self.assertEqual(self.status()['jobs'], [])


if __name__ == '__main__':
    unittest.main()
