#!/usr/bin/env python3
"""Offline generator preview contract. Run after make modules."""
import base64
import csv
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree
import zlib

ROOT = Path(__file__).resolve().parents[1]


class TerrainPreview(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='terrain preview ')
        self.addCleanup(directory.cleanup)
        self.out = Path(directory.name)

    def preview(self, *args, error=None, body='0'):
        command = [sys.executable, ROOT/'tools/probe/terrain_preview.py', '--radius', '3',
                   '--step', '1', '--out', self.out, *args]
        env = dict(os.environ, PROBE_BODY_ID=body)
        env.pop('PROBE_ADDRESS_INDEX', None)
        result = subprocess.run(command, capture_output=True, text=True, env=env, cwd=self.out)
        if error:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(error, result.stderr)
            return
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('finished verified', result.stdout)
        with (self.out/'terrain.csv').open() as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 49*result.stdout.count('derived chunk agrees'))
        self.assertTrue(all(bool(c['section']) == (c['dv'] == '0') for c in rows))
        return rows

    def check_karst(self, cell):
        # Check independent engine data paths. Sparse bounds must match all
        # the one-metre samples from TerrainCubeBlock, including waterEnd.
        self.assertEqual((cell['du'], cell['dv']), ('0', '0'))
        spans = [s.split(':') for s in cell['layers'].split('|')]
        self.assertEqual([s[0] for s in spans], ['C', 'C', 'R'])
        runs = cell['section'].split('|')
        actual = {}
        for i, run in enumerate(runs[:-1]):
            low, kind = run.split(':')
            high = int(runs[i+1].split(':')[0])
            self.assertLess(int(low), high)
            actual.update(dict.fromkeys(range(int(low), high), kind))
        for kind, lo, wet, hi in spans:
            lo, wet, hi = int(lo), int(wet), int(hi)
            for y in range(lo, hi):
                self.assertEqual(actual[y], 'R' if kind == 'R' else 'W' if y < wet else 'A')
        self.assertLess(int(spans[0][1]), int(spans[0][2]))
        self.assertEqual(spans[1][1], spans[1][2])
        self.assertEqual(actual[int(spans[-1][1])-1], 'A')

    def test_comparison(self):
        rows = self.preview()
        self.assertEqual([r['seed'] for r in rows], ['1448040515']*49 + ['1234']*49)
        self.check_karst(rows[24])
        self.assertNotEqual(rows[24]['elevation'], rows[73]['elevation'])
        self.assertNotEqual(rows[24]['layers'], rows[73]['layers'])
        self.assertTrue(any(float(c['grade']) > 0 for c in rows))
        self.assertTrue(all((a['face'], a['u'], a['v']) == (b['face'], b['u'], b['v'])
                            for a, b in zip(rows, rows[49:])))
        doc = ElementTree.parse(self.out/'terrain.svg')
        maps = doc.findall('.//{http://www.w3.org/2000/svg}image')
        self.assertEqual(len(maps), 6)
        for image in maps:
            url = image.attrib['{http://www.w3.org/1999/xlink}href']
            png = base64.b64decode(url.split(',')[1], validate=True)
            self.assertEqual(struct.unpack('>2I', png[16:24]), (7, 7))
            self.assertEqual(len(zlib.decompress(png[41:-16])), 7*(1+3*7))
        # Rerun the same seed independently and compare the numerical grids.
        self.assertEqual(self.preview('--seed', '1448040515'), rows[:49])

    def test_other_karst(self):
        rows = self.preview('--index', '1', '--seed', '1234')
        self.assertEqual((rows[24]['face'], rows[24]['u'], rows[24]['v']), ('0', '43601', '24157'))
        self.check_karst(rows[24])

    def test_edge_and_invalid_locations(self):
        scene = self.out/'edge.dsl'
        scene.write_text('    surface address 0 0 1032 5 0 -0.85;\n')
        rows = self.preview('--scene', scene, '--seed', '0', '--local-scale')
        self.assertIn('Local elevation scales', (self.out/'terrain.svg').read_text())
        self.assertEqual((rows[23]['face'], rows[23]['u'], rows[23]['v']), ('4', '262143', '1032'))
        saved = (self.out/'terrain.csv').read_bytes()
        self.preview('--scene', scene, body='1', error='Homeworld only')
        self.preview('--seed', '4294967296', error='unsigned 32-bit')
        scene.write_text('surface address 0 0 1032 5 0 -0.85\nsurface address wrong\n')
        self.preview('--scene', scene, error='PROBE FAIL')
        self.assertEqual((self.out/'terrain.csv').read_bytes(), saved)


if __name__ == '__main__':
    unittest.main()
