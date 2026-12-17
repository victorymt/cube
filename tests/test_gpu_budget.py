"""Offline admission checks, without a GPU or a sleeping queue."""
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import gpu_budget as gpu


class PreviewBudget(unittest.TestCase):
    def setUp(self):
        self.budget = gpu.Budget()
        self.time = 10
        self.sample = dict(vram_free_mib=4300, gpu_busy_pct=31, mem_available_mib=4400,
                           swap_bytes=0, memory_stall_us=0)
        self.enterContext(patch.object(gpu, 'monotonic', lambda: self.time))
        self.read = self.enterContext(patch.object(gpu, '_read_sample',
                                      side_effect=lambda: dict(self.sample, timestamp=self.time)))

    def check(self, started=0, **updates):
        self.sample.update(updates)
        reason = self.budget.check(started)
        self.time += 0.5
        return reason

    def test_early_load_and_spare_capacity(self):
        self.time = 1
        self.assertTrue(self.check())
        self.read.assert_not_called()
        self.time = 2.5
        self.assertIn('6144', self.check())
        self.assertIn('5120', self.check(mem_available_mib=6144))
        self.assertTrue(self.check(vram_free_mib=5120))
        self.assertTrue(self.check())
        self.assertEqual(self.check(), '')

    def test_polling_cannot_reuse_one_sample(self):
        self.assertTrue(self.check())
        self.time -= 0.4
        for _ in range(10):
            self.assertTrue(self.budget.check(0))
        self.read.assert_called_once()
        self.assertEqual(self.budget.sample['timestamp'], 10)

    def test_new_active_job_or_stale_sample_resets_window(self):
        self.assertTrue(self.check())
        self.assertTrue(self.check())
        self.assertTrue(self.check(started=1))
        self.assertTrue(self.check(started=1))
        self.time += 3
        self.assertTrue(self.check(started=1))
        self.assertTrue(self.check(started=1))
        self.assertEqual(self.check(started=1), '')

    def test_pressure_and_load(self):
        for key, value, marker in [('mem_available_mib', 3583, '3584'), ('vram_free_mib', 3071, '3072'),
                                   ('gpu_busy_pct', 65, 'GPU'), ('memory_stall_us', 10001, '压力'),
                                   ('swap_bytes', 17 << 20, '换页'), ('vram_free_mib', 4150, '分配'),
                                   ('mem_available_mib', 4200, '分配'), ('swap_bytes', -1, '重置')]:
            with self.subTest(key=key, value=value):
                self.budget = gpu.Budget()
                self.assertTrue(self.check())
                self.assertTrue(self.check())
                original = self.sample[key]
                self.assertIn(marker, self.check(**{key: value}))
                self.assertTrue(self.check())
                self.assertTrue(self.check())
                self.sample[key] = original

    def test_missing_counter_or_timeout_falls_back(self):
        self.check()
        self.check()
        for error in [FileNotFoundError(), subprocess.TimeoutExpired('nvidia-smi', .4), ValueError()]:
            self.read.side_effect = error
            self.assertIn('串行', self.check())
            self.assertIsNone(self.budget.sample)
            self.read.reset_mock()
            self.assertIn('串行', self.check())
            self.read.assert_not_called()
            self.time += 5


class ReadCounters(unittest.TestCase):
    def test_exclusive_reads_only_free_vram_with_a_bounded_timeout(self):
        with patch.object(Path, 'read_text', side_effect=AssertionError('unexpected Linux counters')), \
             patch.object(subprocess, 'check_output', return_value='4096\n') as query:
            for remaining, timeout in [(20, .4), (.1, .1)]:
                self.assertEqual(gpu.free_vram_mib(remaining), 4096)
                self.assertIn('--query-gpu=memory.free', query.call_args.args[0])
                self.assertEqual(query.call_args.kwargs['timeout'], timeout)

    def test_exclusive_does_not_invent_headroom(self):
        for result in ('', '4096\n8192', 'N/A', '-512', '256 MiB', '324, 2',
                       FileNotFoundError(), subprocess.TimeoutExpired('nvidia-smi', .4),
                       subprocess.CalledProcessError(1, 'nvidia-smi')):
            with self.subTest(result=result), patch.object(subprocess, 'check_output', side_effect=[result]), \
                 self.assertRaises(gpu.VramUnavailable):
                gpu.free_vram_mib(5)

    def test_gpu_ambiguous_or_missing(self):
        for output in ('', '123, 7\n123, 7\n', '123, N/A', '123, 101'):
            with patch.object(subprocess, 'check_output', return_value=output), self.assertRaises(ValueError):
                gpu._read_sample()

    def test_linux_counters(self):
        with patch.object(subprocess, 'check_output', return_value='4310, 7\n'), \
             patch.object(gpu.os, 'sysconf', return_value=4096), \
             patch.object(Path, 'read_text', side_effect=['MemAvailable:     4194304 kB\n',
                          'some avg10=0.00 total=42\n', 'pswpin 8\npswpout 2\n']):
            row = gpu._read_sample()
            del row['timestamp']
            self.assertEqual(row, dict(gpu_busy_pct=7, vram_free_mib=4310, mem_available_mib=4096,
                                       memory_stall_us=42, swap_bytes=40960))


if __name__ == '__main__':
    unittest.main()
