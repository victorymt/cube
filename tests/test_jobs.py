"""Read-only CPU/GPU overview using temporary Linux queues and no device."""
import contextlib
import fcntl
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import cli, cpu_budget, cpu_queue, gpu_queue, job_queue, jobs


class Jobs(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.lock, self.cpu = self.root / 'gpu', self.root / 'cpu'
        self.enterContext(patch.dict(os.environ, CUBE_GPU_LOCK=str(self.lock), CUBE_CPU_QUEUE=str(self.cpu)))
        self.enterContext(patch('subprocess.Popen', side_effect=AssertionError('child process')))
        self.enterContext(patch.object(gpu_queue.Budget, 'check', side_effect=AssertionError('GPU probe')))
        self.enterContext(patch.object(jobs, 'sleep'))
        self.enterContext(patch.object(cpu_budget, '_PROC', self.root))
        (self.root / 'meminfo').write_text('SwapTotal: 1048576 kB\nSwapFree: 786432 kB\n')
        first = cpu_budget._Reading(10, {4: (10, 5)}, {}, 2048, 1024, (10, 1), (3, 6), 0)
        last = cpu_budget._Reading(10.25, {4: (30, 20)}, {}, 2048, 1024, (20, 2), (4, 7), 2 << 20)
        self.enterContext(patch.object(cpu_budget, '_read', side_effect=[first, last] * 4))

    def overview(self, *options, status=0):
        args = cli.parser().parse_args(['jobs', *options])
        with contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(args.fn(args), status)
        return output.getvalue()

    def ticket(self, folder, running=False, **fields):
        ticket, row = self.enterContext(job_queue.ticket_for(folder, **fields))
        if running:
            row.update(started=gpu_queue.monotonic(), reason='')
            job_queue._write(ticket, row)
        return row

    def test_untouched_queues_and_fresh_memory(self):
        with patch.object(fcntl, 'flock', side_effect=AssertionError('unused lock')):
            data = json.loads(self.overview('--json'))
        self.assertEqual(list(self.root.iterdir()), [self.root / 'meminfo'])
        self.assertEqual(data['cpu']['jobs'], [])
        self.assertEqual(data['gpu']['jobs'], [])
        self.assertIn('T', data['observed_at'])
        r = data['resources']
        self.assertEqual((r['interval_ms'], r['cpu_free'], r['core_budget']), (250, .75, 1))
        self.assertEqual((r['swap_used_mib'], r['swap_total_mib'], r['swap_mib_s']), (256, 1024, 8))

    def test_concurrent_rows_positions_and_no_pruning_or_lease(self):
        cpu, gpu = cpu_queue._folder(self.cpu), gpu_queue._paths(self.lock)[1]
        self.ticket(cpu, True, profile='survey', cores=1, cpus=[4], label='绘图', ram_mib=128)
        self.ticket(cpu, profile='simulate', cores=3, cpus=[], label='模拟', ram_mib=768)
        sample = dict(timestamp=gpu_queue.monotonic()-30, vram_free_mib=5432, gpu_busy_pct=21)
        self.ticket(gpu, True, mode='preview', label='preview A', sample=sample)
        self.ticket(gpu, mode='exclusive', label='film')
        self.ticket(gpu, mode='preview', label='preview B')
        self.lock.touch()
        stale = cpu / 'expired.job'
        stale.write_text('aborted')
        original = fcntl.flock

        def check(fd, flags):
            self.assertFalse(os.path.samestat(self.lock.stat(), os.fstat(fd.fileno())))
            self.assertEqual(flags, fcntl.LOCK_SH | fcntl.LOCK_NB)
            return original(fd, flags)

        with patch.object(fcntl, 'flock', side_effect=check):
            data = json.loads(self.overview('--json'))
            text = self.overview()
        self.assertEqual(stale.read_text(), 'aborted')
        self.assertEqual((data['cpu']['reserved_cores'], data['cpu']['reserved_mib']), (1, 128))
        self.assertEqual([j.get('position') for j in data['gpu']['jobs']], [None, 1, 2])
        self.assertGreaterEqual(data['gpu']['sample']['age_ms'], 30000)
        for name in ['绘图', '绑核 [4]', '申请 3 核', 'preview B', '等待 #2', '准备排队',
                     '5432 MiB', '8.00 MiB/s', f'PID {os.getpid()}']:
            self.assertIn(name, text)
        self.assertEqual(len(cpu_queue.snapshot()['jobs']), 2)
        self.assertFalse(stale.exists())  # Original status retains its cleanup semantics.

    def test_busy_writer_does_not_block_other_queue(self):
        with job_queue._gate(cpu_queue._folder(self.cpu)):
            data = json.loads(self.overview('--json', status=2))
        self.assertIn('更新', data['cpu']['error'])
        self.assertEqual(data['gpu']['running'], 0)
        self.assertIn('resources', data)

    def test_incomplete_live_ticket_preserves_other_queue_and_original_bytes(self):
        cpu = cpu_queue._folder(self.cpu)
        self.ticket(gpu_queue._paths(self.lock)[1], mode='preview', label='ring')
        with job_queue.ticket_for(cpu, profile='survey', cores=1, cpus=[], ram_mib=128) as (ticket, row):
            for bad in ({}, row):  # Missing all fields, then missing only the display label.
                with self.subTest(ticket=bad):
                    with job_queue._gate(cpu):
                        job_queue._write(ticket, bad)
                    before = Path(ticket.name).read_bytes()
                    data = json.loads(self.overview('--json', status=2))
                    self.assertIn('票据', data['cpu']['error'])
                    self.assertEqual(data['gpu']['jobs'][0]['label'], 'ring')
                    self.assertIn('ring', self.overview(status=2))
                    self.assertEqual(Path(ticket.name).read_bytes(), before)

    def test_zero_quota_period_keeps_both_queues(self):
        with patch.object(cpu_budget, '_read', side_effect=ZeroDivisionError('zero period')):
            data = json.loads(self.overview('--json', status=2))
        self.assertIn('error', data['resources'])
        self.assertEqual((data['cpu']['running'], data['gpu']['waiting']), (0, 0))

    def test_unavailable_lock_table_and_incomplete_cache_are_optional(self):
        self.lock.touch()
        gpu = gpu_queue._paths(self.lock)[1]
        self.ticket(gpu, True, mode='preview', label='rift', sample={'timestamp': gpu_queue.monotonic()})
        with patch.object(gpu_queue, 'open', create=True, side_effect=PermissionError('/proc/locks')):
            data = json.loads(self.overview('--json'))['gpu']
            text = self.overview()
        self.assertEqual(data['running'], 1)
        self.assertIsNone(data['legacy_busy'])
        self.assertIsNone(data['legacy_waiting'])
        self.assertIsNone(data['sample'])
        self.assertIn('旧锁未知', text)
        self.assertIn('rift', text)
        self.assertNotIn('GPU 缓存', text)

    @unittest.skipUnless(Path('/proc/locks').is_file(), 'Linux lock table required')
    def test_kernel_lock_without_tickets(self):
        with self.lock.open('ab') as stream:
            fcntl.flock(stream, fcntl.LOCK_EX)
            self.assertTrue(json.loads(self.overview('--json'))['gpu']['legacy_busy'])
        self.assertFalse(json.loads(self.overview('--json'))['gpu']['legacy_busy'])
        self.assertFalse(self.lock.with_name('gpu.queue').exists())

    def test_missing_host_counters_and_private_queue(self):
        self.cpu.mkdir(mode=0o700)
        self.cpu.chmod(0o755)
        with patch.object(cpu_budget, '_read', side_effect=OSError('no counters')):
            data = json.loads(self.overview('--json', status=2))
        self.assertIn('专属', data['cpu']['error'])
        self.assertEqual(data['resources']['error'], 'no counters')
        self.assertFalse(data['gpu']['legacy_busy'])


if __name__ == '__main__':
    unittest.main()
