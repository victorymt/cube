"""Recheck archived G4 decisions without launching the game."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
CHECK = REPO / 'scripts/check-homeworld-g4.py'
MOTION = REPO / 'docs/performance/motion-2026-12-13'
WIND = REPO / 'docs/performance/windmill-2026-12-13'


class HomeworldGate(unittest.TestCase):
    def check(self, root, expected, *options, candidate='candidate'):
        result = subprocess.run([sys.executable, CHECK, root / 'baseline', root / candidate, *options],
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, expected, result.stderr)
        self.assertNotIn('Traceback', result.stderr)
        return result

    def test_full_matrix(self):
        for name, status in [('v8', 1), ('v8packed', 1), ('v8final', 0)]:
            with self.subTest(name=name):
                result = self.check(MOTION, status, candidate=name)
                self.assertTrue(result.stdout.rstrip().endswith((MOTION / name / 'gates.txt').read_text().strip()))

    def test_partial_archive_requires_opt_in(self):
        self.assertIn('captures.tsv', self.check(WIND, 2).stderr)
        result = self.check(WIND, 0, '--site', 'shore', '--site', 'seam', '--site', 'repeat')
        self.assertIn('performance only', result.stdout)
        self.assertTrue(result.stdout.endswith('shore\tPASS\nseam\tPASS\nrepeat\tPASS\n'))

    def test_relative_budget_exceeded_even_within_noise(self):
        for root in (WIND, WIND / 'recheck'):
            result = self.check(root, 1, '--site', 'corner')
            self.assertIn('corner\tcpu_frame_p95_ms=', result.stdout)
            self.assertRegex(result.stdout, r'cpu_frame_p95_ms +.*within noise')

    def test_invalid_site_or_report(self):
        self.assertIn('site name', self.check(WIND, 2, '--site', '../candidate').stderr)
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            for side in ('baseline', 'candidate'):
                shutil.copytree(WIND / side / 'shore', root / side / 'shore')
            report = root / 'baseline/shore/run2.keyvalue'
            lines = [line for line in report.read_text().splitlines() if not line.startswith('cpu_draw_p95_ms=')]
            for value in ('', 'cpu_draw_p95_ms=NaN', 'cpu_draw_p95_ms=bad'):
                report.write_text('\n'.join([*lines, value]))
                result = self.check(root, 2, '--site', 'shore')
                self.assertIn(str(report), result.stderr)
                self.assertIn('cpu_draw_p95_ms', result.stderr)


if __name__ == '__main__':
    unittest.main()
