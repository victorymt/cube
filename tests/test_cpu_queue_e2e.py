"""Run local queue clients in two checkouts with real processes and synthetic capacity."""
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
BUDGET = """
import os, time
from pathlib import Path
class CpuBudget:
    sample = None
    def check(self, request, active):
        if os.getenv('TEST_HOLD'):
            hold = Path(os.environ['TEST_HOLD'])
            hold.with_suffix('.checking').touch()
            deadline = time.monotonic() + 45
            while hold.exists() and time.monotonic() < deadline:
                time.sleep(.02)
        time.sleep(float(os.environ.get('TEST_DELAY', 0)))
        capacity = int(os.environ['TEST_CAPACITY'])
        self.sample = dict(timestamp=time.monotonic(), mem_available_mib=8192,
                           cpu_idle={str(cpu): 1.0 for cpu in os.sched_getaffinity(0)},
                           cpu_capacity=capacity, cpu_free=capacity - sum(j['cores'] for j in active))
        if Path(os.environ['TEST_BUSY']).exists():
            return 'fixture busy'
        return '' if request['cores'] <= self.sample['cpu_free'] else 'fixture full'
"""
WORKER = """
import json, os, sys, time
from pathlib import Path
gate = Path(os.environ['TEST_GATE'])
info = dict(cpus=sorted(os.sched_getaffinity(0)), nice=os.nice(0), args=sys.argv[1:],
            profile=os.getenv('CUBE_CPU_LEASE'), workers=os.getenv('CUBE_CPU_WORKERS'),
            wait_ms=os.getenv('CUBE_CPU_WAIT_MS'), gpu=os.getenv('CUBE_GPU_LEASE'))
if info['profile']:
    info.update(cores=int(os.environ['CUBE_CPU_CORES']),
                inherited=os.get_inheritable(int(os.environ['CUBE_CPU_FD'])))
gate.with_suffix('.tmp').write_text(json.dumps(info))
gate.with_suffix('.tmp').replace(gate.with_suffix('.json'))
deadline = time.monotonic() + 45
while not gate.exists():
    if time.monotonic() > deadline:
        sys.exit(101)
    time.sleep(.02)
"""


@unittest.skipUnless(hasattr(os, 'sched_getaffinity'), 'requires Linux CPU affinity')
class CpuQueueCli(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='cpu queue ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.queue, self.gpu, self.busy = (self.root / n for n in ('queue', 'gpu.lock', 'busy'))
        self.sim_cores = max(1, min(3, len(os.sched_getaffinity(0)) // 2))
        self.env = dict(os.environ, CUBE_CPU_QUEUE=str(self.queue), CUBE_GPU_LOCK=str(self.gpu),
                        TEST_BUSY=str(self.busy), TEST_DELAY='0', TEST_CAPACITY=str(self.sim_cores + 1))
        for key in ('CUBE_CPU_LEASE', 'CUBE_GPU_LEASE', 'CUBE_CPU_WORKERS', 'CUBE_CPU_WAIT_MS',
                    'CUBE_CPU_FD', 'CUBE_CPU_CORES', 'PYTHONPATH', 'TEST_HOLD'):
            self.env.pop(key, None)
        self.left, self.right = self.root / 'left', self.root / 'right'
        for work in (self.left, self.right):
            folder = work / 'tools/devkit'
            folder.mkdir(parents=True)
            shutil.copy(ROOT / 'dev', work)
            for module in (ROOT / 'tools/devkit').glob('*.py'):
                shutil.copy(module, folder)
            (folder / 'cpu_budget.py').write_text(BUDGET)

    @staticmethod
    def stop(job):
        if job.poll() is None:
            job.kill()
            job.wait(timeout=LIMIT)

    def start(self, label, profile=None, *, other=False, resource='cpu', command=None, options=()):
        args = [sys.executable, '-B', 'dev', resource, 'run', '--label', label, *options]
        if other and resource == 'cpu':
            args.extend(['--queue', self.queue])
        if profile:
            args.extend(['--profile', profile])
        args.extend(['--', *(command or [sys.executable, '-c', WORKER])])
        with (self.root / f'{label}.log').open('wb') as output:
            job = subprocess.Popen(args, cwd=self.right if other else self.left, stdout=output,
                                   stderr=subprocess.STDOUT, env=dict(self.env, TEST_GATE=str(self.root / label)))
        self.addCleanup(self.stop, job)
        return job

    def status(self, resource='cpu'):
        cmd = [sys.executable, '-B', 'dev', resource, 'status', '--json']
        data = json.loads(subprocess.check_output(cmd, env=self.env, cwd=self.right, timeout=LIMIT))
        if resource == 'cpu':
            self.assertEqual(data['queue'], str(self.queue))
        return data

    def expect(self, label, job, state='running', resource='cpu', reason=None):
        deadline = time.monotonic() + LIMIT
        marker = self.root / f'{label}.json'
        while True:
            data = self.status(resource)
            row = next((j for j in data['jobs'] if j['label'] == label), {})
            if row.get('state') == state and (reason is None or row['reason'] == reason):
                self.assertEqual(row['pid'], job.pid)
                self.assertGreaterEqual(row['wait_ms'], 0)
                self.assertGreaterEqual(row['run_ms'], 0)
                if state == 'waiting':
                    self.assertFalse(marker.exists())
                    return row
                if marker.exists():
                    child = json.loads(marker.read_text())
                    if resource == 'cpu':
                        self.assertEqual(child['profile'], row['profile'])
                        self.assertEqual(child['cores'], row['cores'])
                        self.assertTrue(child['inherited'])
                        self.assertEqual(child['cpus'], sorted(row['cpus']))
                        self.assertEqual(len(child['cpus']), row['cores'])
                        self.assertGreaterEqual(child['nice'], 10)
                        self.assertGreaterEqual(float(child['wait_ms']), 0)
                        self.assertEqual(int(child['workers']), max(1, row['cores'] - 1))
                        self.assertIsNone(child['gpu'])
                    return child
            if time.monotonic() >= deadline or job.poll() is not None:
                log = (self.root / f'{label}.log').read_text()
                self.fail(f'{label} did not reach {state}: {data}\n{log}')
            time.sleep(.03)

    def finish(self, label, job):
        (self.root / label).touch()
        self.assertEqual(job.wait(timeout=LIMIT), 0)

    def test_checkouts_obey_budget_and_assign_distinct_cpu_sets(self):
        if len(os.sched_getaffinity(0)) < 2:
            self.skipTest('at least two cores required')
        self.busy.touch()
        first = self.start('first')
        self.expect('first', first, 'waiting', reason='fixture busy')
        self.assertEqual(self.status()['sample']['mem_available_mib'], 8192)
        self.busy.unlink()
        sim = self.expect('first', first)
        self.assertEqual((sim['profile'], len(sim['cpus'])), ('simulate', self.sim_cores))
        second = self.start('second', 'survey', other=True)
        survey = self.expect('second', second)
        self.assertEqual((survey['profile'], len(survey['cpus'])), ('survey', 1))
        self.assertTrue(set(sim['cpus']).isdisjoint(survey['cpus']))
        third = self.start('third', 'simulate', other=True)
        self.expect('third', third, 'waiting')
        self.finish('first', first)
        replacement = self.expect('third', third)
        self.assertTrue(set(replacement['cpus']).isdisjoint(survey['cpus']))
        self.finish('second', second)
        self.finish('third', third)
        self.assertEqual(self.status()['jobs'], [])

    def test_small_request_cannot_overtake_earlier_large_request(self):
        if self.sim_cores < 2:
            self.skipTest('simulation must use more cores than survey')
        first = self.start('first')
        self.expect('first', first)
        second = self.start('second', other=True)
        self.expect('second', second, 'waiting', reason='fixture full')
        last = self.start('last', 'survey')
        self.expect('last', last, 'waiting', reason='等候队首任务')
        self.finish('first', first)
        self.expect('second', second)
        self.expect('last', last)
        self.finish('second', second)
        self.finish('last', last)

    def test_concurrent_checkouts_cannot_reuse_cores_or_exceed_four_jobs(self):
        # Even unlimited budget must respect the caller's affinity and parallelism cap.
        allowed = os.sched_getaffinity(0)
        cap = min(len(allowed), 4)
        self.env['TEST_CAPACITY'] = '99'
        self.busy.touch()
        jobs = {str(i): self.start(str(i), 'survey', other=i % 2) for i in range(cap + 1)}
        for label, job in jobs.items():
            self.expect(label, job, 'waiting')
        order = [row['label'] for row in self.status()['jobs']]
        self.assertCountEqual(order, jobs)
        self.busy.unlink()
        cores = [self.expect(label, jobs[label])['cpus'][0] for label in order[:-1]]
        self.assertEqual(len(set(cores)), cap)
        self.assertTrue(set(cores) <= allowed)
        reason = '已有四项 CPU 任务在运行' if cap == 4 else '等待可绑定的空闲逻辑核'
        self.expect(order[-1], jobs[order[-1]], 'waiting', reason=reason)
        self.finish(order[0], jobs[order[0]])
        child = self.expect(order[-1], jobs[order[-1]])
        self.assertTrue(set(child['cpus']).isdisjoint(cores[1:]))
        for label in order[1:]:
            self.finish(label, jobs[label])
        self.assertEqual(self.status()['jobs'], [])

    def test_cpu_and_gpu_do_not_hold_each_others_lock(self):
        gpu = self.start('graphics', resource='gpu')
        self.expect('graphics', gpu, resource='gpu')
        cpu = self.start('cpu', other=True)
        self.expect('cpu', cpu)
        self.finish('graphics', gpu)
        again = self.start('again', resource='gpu')
        self.expect('again', again, resource='gpu')
        self.finish('again', again)
        self.finish('cpu', cpu)

    def test_status_available_during_sampling(self):
        hold = self.root / 'hold'
        hold.touch()
        self.env['TEST_HOLD'] = str(hold)
        head = self.start('slow')
        deadline = time.monotonic() + LIMIT
        while not hold.with_suffix('.checking').exists():
            if time.monotonic() >= deadline or head.poll() is not None:
                self.fail((self.root / 'slow.log').read_text())
            time.sleep(.02)
        self.expect('slow', head, 'waiting')
        hold.unlink()
        self.expect('slow', head)
        self.finish('slow', head)

    def test_timeout_cancel_and_abnormal_exit(self):
        self.busy.touch()
        head = self.start('cancel')
        self.expect('cancel', head, 'waiting', reason='fixture busy')
        expired = self.start('never', options=['--wait-timeout', '0.15'])
        self.assertEqual(expired.wait(timeout=LIMIT), 124)
        self.assertFalse((self.root / 'never.json').exists())
        head.send_signal(signal.SIGINT)
        self.assertEqual(head.wait(timeout=LIMIT), 130)
        self.busy.unlink()
        self.env['TEST_DELAY'] = '0.4'
        late = self.start('late', options=['--wait-timeout', '0.15'], command=['/bin/true'])
        self.assertEqual(late.wait(timeout=LIMIT), 124)
        self.env['TEST_DELAY'] = '0'
        killed = self.start('killed')
        self.expect('killed', killed)
        killed.kill()
        self.assertEqual(killed.wait(timeout=LIMIT), -signal.SIGKILL)
        error = self.start('error', command=[sys.executable, '-c', 'raise SystemExit(37)'])
        self.assertEqual(error.wait(timeout=LIMIT), 37)
        missing = self.start('missing', command=[self.root / 'no-program'])
        self.assertNotEqual(missing.wait(timeout=LIMIT), 0)
        self.assertEqual(self.status()['jobs'], [])

    def test_zero_timeout_allows_one_attempt(self):
        def attempt(label):
            job = self.start(label, options=['--wait-timeout', '0'], command=['/bin/true'])
            return job.wait(timeout=LIMIT)
        self.busy.touch()
        self.assertEqual(attempt('busy'), 124)
        self.busy.unlink()
        self.assertEqual(attempt('free'), 0)

    def test_invalid_queue_parameters_never_start_a_command(self):
        for i, options in enumerate([['--wait-timeout', 'nan'], ['--wait-timeout', '-1'],
                                     ['--wait-timeout', 'inf'], ['--profile', 'invalid'],
                                     ['--label', ' '], ['--queue', self.root / 'public']]):
            with self.subTest(options=options):
                if options[0] == '--queue':
                    options[1].mkdir()
                    options[1].chmod(0o755)
                job = self.start(f'invalid{i}', options=options, command=['/bin/true'])
                self.assertEqual(job.wait(timeout=LIMIT), 2)
        self.assertEqual(self.status()['jobs'], [])

    def test_custom_queue_directory_keeps_unrelated_job_files(self):
        self.queue.mkdir(mode=0o700)
        sentinel = self.queue / 'my-render.job'
        sentinel.write_text('existing user job')
        self.assertEqual(self.status()['jobs'], [])
        self.assertEqual(sentinel.read_text(), 'existing user job')
        job = self.start('survey', 'survey', other=True)
        self.expect('survey', job)
        self.finish('survey', job)
        self.assertEqual(self.status()['jobs'], [])
        self.assertEqual(sentinel.read_text(), 'existing user job')

    def test_worker_keeps_cpu_reservation_when_wrapper_exits(self):
        self.env['TEST_CAPACITY'] = '1'
        cmd = ['/bin/sh', '-c', '"$@" & wait', 'shell', sys.executable, '-c', WORKER]
        wrapper = self.start('child', 'survey', command=cmd)
        self.addCleanup((self.root / 'child').touch)
        self.expect('child', wrapper)
        wrapper.kill()
        wrapper.wait(timeout=LIMIT)
        next_job = self.start('next', 'survey', other=True)
        self.expect('next', next_job, 'waiting')
        self.assertIn('child', [row['label'] for row in self.status()['jobs']])
        (self.root / 'child').touch()
        self.expect('next', next_job)
        self.finish('next', next_job)
        self.assertEqual(self.status()['jobs'], [])

    def test_nested_queues_fail_promptly(self):
        for outer, inner in (('cpu', 'cpu'), ('gpu', 'cpu'), ('cpu', 'gpu')):
            cmd = [sys.executable, '-B', self.right / 'dev', inner, 'run',
                   '--wait-timeout', '1', '--', '/bin/true']
            job = self.start(outer + inner, resource=outer, command=cmd)
            self.assertEqual(job.wait(timeout=LIMIT), 2)
        with self.gpu.open('ab') as legacy:
            fcntl.flock(legacy, fcntl.LOCK_EX)
            cmd = [sys.executable, '-B', 'dev', 'cpu', 'run', '--wait-timeout', '1', '--', '/bin/true']
            job = subprocess.run(cmd, cwd=self.left, env=self.env, pass_fds=[legacy.fileno()],
                                 timeout=LIMIT, capture_output=True)
            self.assertEqual(job.returncode, 2, job.stderr)
        self.env.update(CUBE_CPU_LEASE='survey', CUBE_GPU_LEASE='exclusive')
        for resource in ('cpu', 'gpu'):
            self.assertEqual(self.status(resource)['jobs'], [])

    def test_voxelcraft_name_does_not_rewrite_arbitrary_command(self):
        stub = self.root / 'voxelcraft'
        stub.symlink_to(sys.executable)
        job = self.start('auto', 'simulate', command=[stub, '-B', '-c', WORKER, '--debug-simulate'])
        info = self.expect('auto', job)
        self.assertEqual(info['args'], ['--debug-simulate'])
        self.finish('auto', job)


if __name__ == '__main__':
    unittest.main()
