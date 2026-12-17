#!/usr/bin/env python3
"""Offline landscape survey sampling. Run after make modules."""
import csv
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/survey'))
import sample


class SurveySample(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.binary = sample.build_probe()

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='survey samples ')
        self.addCleanup(directory.cleanup)
        self.out = Path(directory.name)

    def test_full_resolution_and_location(self):
        args = (1234, 0, 43601, 24157, 1, 1)
        with patch.dict(os.environ, PROBE_ADDRESS_INDEX='44', PROBE_BODY_ID='5',
                        PROBE_ALLOW_UNVERIFIED='1'):
            grid = sample.read_grid(sample.sample(self.out, *args))
        log = (self.out/'probe.log').read_text()
        self.assertIn('declared face=0 u=43601 v=24157 ', log)
        self.assertIn('resolved chunk body=0 face=0 u=2725 v=1509 ', log)
        self.assertIn('derived chunk agrees with the scene (centre column)', log)
        self.assertIn('finished verified', log)
        self.assertNotIn('UNVERIFIED', log)
        self.assertEqual(grid[4]['layers'].count('C:'), 2)
        self.assertIn('R:', grid[4]['layers'])
        self.assertIn(':W|', grid[4]['section'])

        # The same engine address is also in the older preview fixture. All
        # shared fields must be identical, including metre-by-metre spans.
        preview = self.out/'preview.csv'
        env = dict(os.environ, PROBE_BODY_ID='0', PROBE_ADDRESS_INDEX='1',
                   PROBE_ALLOW_UNVERIFIED='0', TERRAIN_GRID=str(preview))
        subprocess.run([*sample.DRIVER, 'run', '@terrain', '--reuse', '--scene',
                        'tools/probe/karst.dsl', '--', '1', '1', '1234'],
                       cwd=ROOT, env=env, check=True, stdout=subprocess.PIPE)
        with preview.open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual([{k: r[k] for k in rows[0]} for r in grid], rows)

        coarse = sample.read_grid(sample.sample(self.out/'other', *args, coarse=True))
        self.assertEqual(coarse, [dict(r, section='') for r in grid])
        for key, bad in (('u', '43602'), ('seed', '0'), ('du', '-1'), ('section', ''),
                         ('surface_water', '1'), ('x', 'nan'), ('sea_level', 'inf')):
            with self.subTest(key=key), self.assertRaises(ValueError):
                sample.validate_grid(grid[:4] + [dict(grid[4], **{key: bad})] + grid[5:], *args)
        with self.assertRaisesRegex(ValueError, 'samples'):
            sample.validate_grid(grid[1:], *args)

    def test_cube_seam_and_large_stride(self):
        before = self.binary.stat().st_mtime_ns
        seam = sample.read_grid(sample.sample(self.out/'edge', 0, 0, 0, 1032, 1, 1))
        self.assertEqual((seam[3]['face'], seam[3]['u'], seam[3]['v']), ('4', '262143', '1032'))
        self.assertEqual(seam[4]['seed'], str(sample.DEFAULT_SEED))
        centre = sample.FACE_SIZE//2
        grid = sample.read_grid(sample.sample(self.out/'wide', 0xffffffff, 5, centre, centre,
                                              2, 65535, coarse=True))
        self.assertEqual((grid[0]['u'], grid[-1]['v']), ('2', '262142'))
        self.assertTrue(all(r['face'] == '5' and r['seed'] == '4294967295' for r in grid))
        self.assertTrue(all(not r['section'] and float(r['z']) < 0 for r in grid))
        self.assertEqual(before, self.binary.stat().st_mtime_ns)

    def test_reject_bad_input_and_preserve_previous_results(self):
        for args in [(0, 6, 5, 5, 1, 1), (0, 2, -1, 7, 1, 1), (1 << 32, 1, 5, 5, 1, 1),
                     (0, 4, 5, 5, 96, 65535), (0, 0, 5, 5, 0, 3), (0, 0, 5, 5, 1, 0)]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                sample.sample(self.out, *args)
        for name in ('anchor.dsl', 'probe.log', 'terrain.csv'):
            (self.out/name).write_bytes(b'previous')
        with patch.object(sample, 'DRIVER', ('false',)), self.assertRaisesRegex(RuntimeError, 'verify'):
            sample.sample(self.out, 0, 3, 5, 5, 1, 1)
        self.assertEqual([p.read_bytes() for p in self.out.iterdir()], [b'previous'] * 3)
        with self.assertRaisesRegex(ValueError, 'header'):
            sample.read_grid(self.out/'terrain.csv')
        (self.out/'terrain.csv').write_text(','.join(sample.FIELDS) + '\n0,1,2\n')
        with self.assertRaisesRegex(ValueError, 'field count'):
            sample.read_grid(self.out/'terrain.csv')

    def test_reuse_refuses_stale_binary(self):
        # Copy only the driver and its executable. Leave the developer's build
        # timestamps alone while simulating an edit in the middle of a survey.
        tools = self.out/'tools/probe'
        tools.mkdir(parents=True)
        for name in ('probe.sh', 'probe_support.h', 'terrain_preview.c'):
            shutil.copy2(ROOT/'tools/probe'/name, tools/name)
        (self.out/'build').symlink_to(ROOT/'build', target_is_directory=True)
        binary = self.out/'.probes/bin/@terrain'
        binary.parent.mkdir(parents=True)
        shutil.copy2(self.binary, binary)
        newer = binary.stat().st_mtime + 10
        os.utime(tools/'terrain_preview.c', (newer, newer))
        result = subprocess.run([*sample.DRIVER, 'run', '@terrain', '--reuse', '--scene',
                                 ROOT/'tools/probe/karst.dsl'], cwd=self.out,
                                capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('probe input changed', result.stderr)
        self.assertIn('terrain_preview.c', result.stderr)


if __name__ == '__main__':
    unittest.main()
