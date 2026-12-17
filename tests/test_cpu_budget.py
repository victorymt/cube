"""Deterministic CPU admission tests without running a simulation or requesting a GPU."""
from dataclasses import replace
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import cpu_budget as cpu


SIM = dict(cores=3, ram_mib=768)
SURVEY = dict(cores=1, ram_mib=128)


def reading(t=10, **changes):
    ticks = {key: (int(100 * t), int(80 * t)) for key in range(24)}
    base = cpu._Reading(t, ticks, {}, 8192, 8192, (100, 200), (300, 400), 500)
    return replace(base, **changes)


class CpuBudgetTest(unittest.TestCase):
    def setUp(self):
        self.budget = cpu.CpuBudget()

    def check(self, current, active=(), request=SIM):
        with patch.object(cpu, '_read', return_value=current):
            return self.budget.check(request, active)

    def test_warm_up_stale_and_affinity_changes(self):
        self.assertTrue(self.check(reading()))
        self.assertTrue(self.check(reading(10.1)))
        self.assertEqual(self.check(reading(10.25)), '')
        self.assertEqual(self.budget.sample['core_budget'], 7)
        self.assertAlmostEqual(self.budget.sample['cpu_free'], 19.2)
        self.assertTrue(self.check(reading(14)))
        self.assertTrue(self.check(reading(14.25, ticks={0: (500, 450)})))
        self.assertEqual(self.check(reading(14.5, ticks={0: (525, 470)})), '')
        self.assertEqual(self.budget.sample['cpu_idle'], {'0': 0.8})

    def test_active_reservations_before_jobs_allocate(self):
        self.check(reading())
        self.assertEqual(self.check(reading(10.25), [SIM]), '')
        self.assertEqual(self.check(reading(10.5), [SIM, SIM], SURVEY), '')
        self.assertIn('并行额度', self.check(reading(10.75), [SIM, SIM]))
        self.assertIn('1536', self.check(reading(11, memory=2047), [SIM]))
        self.assertEqual(self.check(reading(11.25, memory=2048), [SIM]), '')
        self.assertEqual(self.budget.sample['reserved_mib'], 768)
        self.assertIn('内存', self.check(reading(11.5, memory=1024)))

    def test_fewer_idle_cores_than_total_capacity(self):
        self.check(reading())
        ticks = {k: (1025, 805) for k in range(24)}
        self.assertIn('空闲', self.check(reading(10.25, ticks=ticks), [SIM]))
        self.assertAlmostEqual(self.budget.sample['cpu_free'], 4.8)
        self.assertEqual(self.check(reading(10.5)), '')

    def test_fractional_parent_quota_and_real_consumption(self):
        self.check(reading(10, quotas={'slice': (.5, 0)}))
        self.assertEqual(self.check(reading(10.25, quotas={'slice': (.5, 25000)})), '')
        self.assertAlmostEqual(self.budget.sample['cpu_free'], .4)
        self.assertIn('空闲', self.check(reading(10.5, quotas={'slice': (.5, 100000)})))
        self.assertIn('并行额度', self.check(reading(10.75, quotas={'slice': (.5, 101000)}), [SURVEY], SURVEY))

    def test_pressure_recovery_and_reset(self):
        self.check(reading())
        for n, (change, reason) in enumerate([({'memory_pressure': (300, 30000)}, '内存压力'),
                                               ({'cpu_pressure': (129000, 200)}, 'CPU 等待压力'),
                                               ({'swap': 20 << 20}, '换页')]):
            with self.subTest(change=change):
                t = 10.25 + n
                self.assertIn(reason, self.check(reading(t, **change)))
                self.assertEqual(self.check(reading(t + .25, **change)), '')
                self.assertIn('重置', self.check(reading(t + .50)))
                self.assertTrue(self.check(reading(t + .75)))

    def test_adding_a_job_requires_less_pressure_than_first_job(self):
        for change, reason in [({'memory_pressure': (15300, 400)}, '内存压力'),
                               ({'cpu_pressure': (100, 75200)}, 'CPU 等待压力'),
                               ({'swap': 10 << 20}, '换页')]:
            with self.subTest(change=change):
                self.budget = cpu.CpuBudget()
                self.check(reading())
                self.assertIn(reason, self.check(reading(10.25, **change), [SIM]))
                self.assertEqual(cpu._reason(self.budget.sample, SIM, []), '')
                self.assertEqual(self.check(reading(10.5, **change), [SIM]), '')

    def test_unreadable_counters_recheck(self):
        for error in [FileNotFoundError(), ValueError(), IndexError(), ZeroDivisionError()]:
            with patch.object(cpu, '_read', side_effect=error):
                self.assertIn('稍后重试', self.budget.check(SURVEY, []))
                self.assertIsNone(self.budget.sample)
        self.assertTrue(self.check(reading()))
        self.assertEqual(self.check(reading(10.25)), '')


class LinuxCountersTest(unittest.TestCase):
    def setUp(self):
        directory = self.enterContext(tempfile.TemporaryDirectory())
        root = Path(directory)
        self.proc = root / 'proc'
        self.parent = root / 'slice'
        self.leaf = self.parent / 'game'
        self.leaf.mkdir(parents=True)
        (self.proc / 'self').mkdir(parents=True)
        (self.proc / 'pressure').mkdir()
        (self.proc / 'self/cgroup').write_text('0::/slice/game\n')
        (self.proc / 'meminfo').write_text('MemAvailable:    8388608 kB\n')
        (self.proc / 'vmstat').write_text('pswpin 9\npswpout 1\n')
        (self.proc / 'stat').write_text('cpu  80 0 0 120\ncpu0 20 0 0 80\n'
                                       'cpu1 60 0 0 40 0 0 0 0 10 0\nintr 9\n')
        for channel in ('cpu', 'memory'):
            (self.proc / 'pressure' / channel).write_text('some avg10=0.00 total=13\n')
            (self.leaf / (channel + '.pressure')).write_text('some avg10=0.00 total=14\n')
        (self.parent / 'cpu.max').write_text('50000 100000\n')
        (self.parent / 'cpu.stat').write_text('usage_usec 45000\n')
        (self.parent / 'memory.max').write_text(str(4096 << 20))
        (self.parent / 'memory.high').write_text(str(2048 << 20))
        (self.parent / 'memory.current').write_text(str(1200 << 20))
        (self.leaf / 'cpu.max').write_text('max 100000\n')
        (self.leaf / 'memory.max').write_text('max\n')
        self.enterContext(patch.object(cpu, '_PROC', self.proc))
        self.enterContext(patch.object(cpu, '_CGROUP', root))
        self.enterContext(patch.object(cpu.os, 'sched_getaffinity', return_value={1}))
        self.enterContext(patch.object(cpu.os, 'sysconf', return_value=4096))

    def test_select_affinity_and_ancestor_constraints(self):
        row = cpu._read()
        self.assertEqual(row.ticks, {1: (100, 40)})
        self.assertEqual(row.quotas, {self.parent: (.5, 45000)})
        self.assertEqual(row.group_memory, 644)
        self.assertEqual(row.cpu_pressure, (13, 14))
        self.assertEqual(row.swap, 40960)
        self.assertEqual(row.memory, 8192)

    def test_parent_memory_high_holds_job_until_sibling_usage_drops(self):
        budget = cpu.CpuBudget()
        with patch.object(cpu, 'monotonic', side_effect=[10, 10.25, 10.5]):
            self.assertTrue(budget.check(SIM, []))
            (self.proc / 'stat').write_text('cpu1 60 0 0 65\n')
            self.assertIn('644 MiB', budget.check(SIM, []))
            (self.parent / 'memory.current').write_text(str(1024 << 20))
            (self.proc / 'stat').write_text('cpu1 60 0 0 90\n')
            self.assertEqual(budget.check(SIM, []), '')
            self.assertEqual(budget.sample['ram_budget_mib'], 820)

    def test_missing_swap_counter_or_inaccessible_group(self):
        (self.proc / 'self/cgroup').write_text('0::/../outside\n')
        with self.assertRaises(ValueError):
            cpu._read()
        (self.proc / 'self/cgroup').write_text('0::/slice/game\n')
        (self.proc / 'vmstat').write_text('pswpin 0\n')
        with self.assertRaises(ValueError):
            cpu._read()


if __name__ == '__main__':
    unittest.main()
