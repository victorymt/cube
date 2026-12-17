"""Local GPU queue tests. Use real flocks and synthetic resource readings."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import redirect_stderr
import fcntl
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import gpu_queue as queue


class GpuQueue(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.lock = Path(directory.name) / 'gpu.lock'
        env = patch.dict(os.environ, CUBE_GPU_LOCK=str(self.lock), CUBE_GPU_LEASE='')
        env.start()
        self.addCleanup(env.stop)

    def test_exceptions_release_both_locks(self):
        with self.assertRaisesRegex(RuntimeError, 'cancel'):
            with queue.lease(mode='preview', label='裂谷') as job:
                self.assertGreaterEqual(job.wait_ms, 0)
                with self.assertRaises(ValueError):
                    with queue.lease():
                        self.fail('nested lease')
                self.assertEqual(queue.snapshot()['jobs'][0]['label'], '裂谷')
                raise RuntimeError('cancel')
        self.assertEqual(queue.snapshot()['jobs'], [])
        with queue.lease(timeout=0), self.lock.open('ab') as other:
            self.assertFalse(queue._try(other, fcntl.LOCK_SH))

    def test_validation(self):
        for args in ({'label': '\n'}, {'label': 'a' * 81}, {'mode': 'bad'},
                     {'min_free_vram_mib': -1}, {'min_free_vram_mib': 1.5}, {'min_free_vram_mib': True},
                     {'mode': 'preview', 'min_free_vram_mib': 1},
                     {'timeout': -1}, {'timeout': float('inf')}, {'timeout': float('nan')}):
            with self.assertRaises(ValueError), queue.lease(**args):
                self.fail('invalid request')
        self.assertFalse(self.lock.exists())

    def test_vram_probe_holds_only_gpu_lock_and_releases_it_between_retries(self):
        readings = iter([1000, 3072])

        def probe(remaining):
            self.assertTrue(0 < remaining <= 30)
            # The nonblocking reader would fail if the probe held the gate.
            state = queue.snapshot(read_only=True)
            self.assertFalse(state['legacy_busy'])
            self.assertEqual(state['jobs'][0]['state'], 'waiting')
            with self.lock.open('ab') as other:
                self.assertFalse(queue._try(other, fcntl.LOCK_SH))
            return next(readings)

        def retry(seconds):
            self.assertEqual(seconds, 1)
            state = queue.snapshot()
            self.assertFalse(state['legacy_busy'])
            self.assertEqual(state['jobs'][0]['reason'], '空闲显存 1000 MiB，需 3072 MiB')
            with self.lock.open('ab') as other:
                self.assertTrue(queue._try(other, fcntl.LOCK_EX))

        with patch.object(queue, 'free_vram_mib', side_effect=probe) as read, \
             patch.object(queue, 'sleep', side_effect=retry):
            with queue.lease(timeout=0) as job:
                self.assertIsNone(job.vram_free_mib)
            with self.assertRaises(TimeoutError), queue.lease(timeout=0, min_free_vram_mib=1):
                self.fail('no time to probe')
            read.assert_not_called()
            with queue.large_capture('4K') as job:
                self.assertEqual(job.vram_free_mib, 3072)
                row, = queue.snapshot()['jobs']
                self.assertEqual((row['mode'], row['state'], row['vram_free_mib']), ('exclusive', 'running', 3072))
                with self.lock.open('ab') as other:
                    self.assertFalse(queue._try(other, fcntl.LOCK_SH))
            self.assertEqual(read.call_count, 2)
        self.assertEqual(queue.snapshot()['jobs'], [])

    def test_vram_bound_applies_to_legacy_wait_and_cannot_grant_a_late_reading(self):
        with patch.object(queue, '_VRAM_WAIT_SECONDS', .05), \
             patch.object(queue, 'free_vram_mib') as read, self.lock.open('ab') as legacy:
            fcntl.flock(legacy, fcntl.LOCK_EX)
            with self.assertRaisesRegex(TimeoutError, '原有 GPU 锁'), queue.large_capture('legacy'):
                self.fail('overlapped a legacy writer')
            read.assert_not_called()

        clock = [queue.monotonic()]

        def expired(remaining):
            clock[0] += 31
            return 8192

        with patch.object(queue, 'monotonic', side_effect=lambda: clock[0]), \
             patch.object(queue, 'free_vram_mib', side_effect=expired), \
             self.assertRaises(TimeoutError), queue.large_capture('late'):
            self.fail('admitted an expired request')
        self.assertEqual(queue.snapshot()['jobs'], [])

    def test_low_readings_do_not_extend_the_limit(self):
        clock = [queue.monotonic()]

        def advance(seconds):
            clock[0] += seconds

        with patch.object(queue, 'monotonic', side_effect=lambda: clock[0]), \
             patch.object(queue, 'sleep', side_effect=advance), \
             patch.object(queue, 'free_vram_mib', side_effect=[100] * 30 + [4096]) as probe:
            with self.assertRaisesRegex(TimeoutError, '100 MiB'), queue.large_capture('low'):
                self.fail('repeated probes extended the deadline')
            self.assertEqual(probe.call_count, 30)
        self.assertEqual(queue.snapshot()['jobs'], [])

    def test_large_capture_fallback_is_only_for_unavailable_initial_reading(self):
        unavailable = queue.VramUnavailable('no device')
        with redirect_stderr(io.StringIO()) as warnings, \
             patch.object(queue, 'free_vram_mib', side_effect=unavailable):
            with self.assertRaises(queue.VramUnavailable), queue.lease(min_free_vram_mib=1):
                self.fail('explicit budget must fail closed')
            with queue.large_capture('fallback') as job:
                self.assertIsNone(job.vram_free_mib)
                self.assertEqual(queue.snapshot()['jobs'][0]['mode'], 'exclusive')
            self.assertEqual(warnings.getvalue().count('no device'), 1)
        with redirect_stderr(io.StringIO()) as warnings, patch.object(queue, 'sleep'), \
             patch.object(queue, 'free_vram_mib', side_effect=[0, unavailable, 4096]):
            with self.assertRaisesRegex(ValueError, '上次检查显存不足'), queue.large_capture('low'):
                self.fail('lost the reading after an insufficient sample')
            with self.assertRaises(queue.VramUnavailable), queue.large_capture('body'):
                raise unavailable
            self.assertEqual(warnings.getvalue(), '')
        self.assertEqual(queue.snapshot()['jobs'], [])

    @unittest.skipUnless(Path('/proc/self/fdinfo').exists(), 'requires Linux fdinfo')
    def test_inherited_flock_only_blocks_the_same_lock(self):
        cli = [sys.executable, '-B', Path(__file__).resolve().parents[1] / 'dev',
               'gpu', 'run', '--wait-timeout', '.25', '--', '/bin/true']
        same = subprocess.run(['flock', self.lock, *cli], capture_output=True, timeout=5)
        self.assertEqual(same.returncode, 2)
        self.assertIn(b'flock', same.stderr)
        other = subprocess.run(['flock', self.lock.with_suffix('.other'), *cli], timeout=5)
        self.assertEqual(other.returncode, 0)

    @unittest.skipUnless(Path('/proc/self/fdinfo').exists(), 'requires Linux fdinfo')
    def test_inherited_open_fd_and_hard_link(self):
        alias = self.lock.with_suffix('.alias')
        with self.lock.open('ab') as existing:
            alias.hardlink_to(self.lock)
            os.set_inheritable(existing.fileno(), True)
            with queue.lease(alias, timeout=0):
                pass  # An inherited but unlocked descriptor is harmless.
            fcntl.flock(existing, fcntl.LOCK_EX)
            with self.assertRaisesRegex(ValueError, 'flock'), queue.lease(alias, timeout=0):
                self.fail('relocked a hard link to the same inode')

    def test_recheck_after_slow_budget(self):
        # The probe must not stall status. Replace the running preview
        # mid-probe; its successful result cannot admit a second job now.
        probing, done, rechecked = (threading.Event() for _ in range(3))
        starts = []

        def probe(started):
            starts.append(started)
            if len(starts) == 1:
                probing.set()
                self.assertTrue(done.wait(timeout=4))
                return ''
            rechecked.set()
            return 'busy'

        def follower():
            with queue.lease(mode='preview', label='second', timeout=6):
                return queue.snapshot()['jobs']

        with patch.object(queue.Budget, 'check', side_effect=probe), ThreadPoolExecutor(1) as pool:
            with queue.lease(mode='preview'):
                future = pool.submit(follower)
                self.assertTrue(probing.wait(timeout=4))
                self.assertEqual(len(queue.snapshot()['jobs']), 2)
            # Queue discipline prevents a new leader from skipping the
            # waiting request. It becomes the sole job when the probe ends.
            done.set()
            jobs = future.result(timeout=5)
        self.assertEqual([j['label'] for j in jobs], ['second'])
        self.assertFalse(jobs[0]['follower'])
        self.assertFalse(rechecked.is_set())

    def test_cached_sample_and_no_probe_for_status(self):
        def probe(owner, started):
            owner.sample = dict(timestamp=queue.monotonic(), gpu_busy_pct=15,
                                mem_available_mib=7000, vram_free_mib=4400)
            return ''

        def follower():
            with queue.lease(mode='preview', timeout=4):
                with patch.object(queue.Budget, 'check', side_effect=AssertionError):
                    return queue.snapshot()

        self.assertIsNone(queue.snapshot()['sample'])
        with patch.object(queue.Budget, 'check', probe), queue.lease(mode='preview'), ThreadPoolExecutor(1) as pool:
            data = pool.submit(follower).result(timeout=6)
        self.assertEqual(len(data['jobs']), 2)
        self.assertEqual(data['sample']['gpu_busy_pct'], 15)
        self.assertGreaterEqual(data['sample']['age_ms'], 0)
        self.assertIsNone(queue.snapshot()['sample'])


if __name__ == '__main__':
    unittest.main()
