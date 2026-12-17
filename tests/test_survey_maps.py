#!/usr/bin/env python3
"""Offline map and profile rendering, independent of the game and the graphics driver."""
import base64
import csv
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from xml.etree import ElementTree as ET
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/survey'))
import maps
import sample

SVG = '{http://www.w3.org/2000/svg}'


class SurveyMaps(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.csv = self.root/'terrain.csv'
        # Synthetic grid for exact geometry checks. The centre transect spans
        # 16 face cells but only 2 * hypot(3, 4) = 10 m along the baseline.
        self.site = dict(id='s001', seed=314, face=0, u=0, v=24, step=8, radius=1,
                         camera=dict(du=-8, dv=8, target_du=0, target_dv=0))
        self.grid = []
        for v in (-1, 0, 1):
            for u in (-1, 0, 1):
                row = dict.fromkeys(sample.FIELDS, '0')
                row.update(seed='314', face='4' if u < 0 else '0',
                           u=str(8*u % sample.FACE_SIZE), v=str(8*v+24),
                           du=str(8*u), dv=str(8*v), elevation=str((v+1)*3+u+1),
                           x=str(3*u), y=str(v), z=str(4*u), water_level='', layers='',
                           section='' if v else '-3:L|-2:R|0:W|1:I|2:A|5:R|7')
                self.grid.append(row)
        self.grid[0].update(surface_water='1', water_level='1')
        self.grid[-1]['ice_depth'] = '2'
        with self.csv.open('w', encoding='utf8', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=sample.FIELDS)
            writer.writeheader()
            writer.writerows(self.grid)
        self.digest = hashlib.sha256(self.csv.read_bytes()).hexdigest()

    def test_map_and_section_share_source_and_centres(self):
        maps.render_maps(self.root, self.site, self.grid)
        expected = maps.plates(self.site, self.grid, self.digest)
        for name, source in zip(('terrain', 'profile'), expected):
            self.assertEqual((self.root/f'{name}.svg').read_bytes(), source.encode())
            svg = ET.fromstring(source)
            self.assertEqual(svg.get('data-kind'), name)
            self.assertEqual(svg.get('data-grid-sha256'), self.digest)
            self.assertEqual(svg.get('data-site'), 's001')
            self.assertEqual(svg.get('data-camera-du'), '-8')
            self.assertIsNone(svg.find('.//'+SVG+'script'))
            self.assertIn('10.0 m', source)
            self.assertIn('8 格', source)
            left, right, top, bottom = map(float, svg.get('data-transect').split())
            self.assertLess(left, right)
            if name == 'terrain':
                self.assertIn('跨面展开', source)
                self.assertEqual(top, bottom)
                self.assertEqual((top, left, right), (492, 192, 672))
                marker = svg.find(SVG+'circle')
                self.assertEqual(float(marker.get('cx')), left)
                self.assertEqual(float(marker.get('cy')), top + (right-left)/2)
                href = svg.find(SVG+'image').get('{http://www.w3.org/1999/xlink}href')
                self.assertTrue(href.startswith('data:image/png;base64,'))
                png = base64.b64decode(href.split(',')[1], validate=True)
                self.assertEqual(struct.unpack('>2I', png[16:24]), (3, 3))
                pixels = zlib.decompress(png[41:-16])
                self.assertEqual(pixels[1:4], bytes.fromhex(maps.LAND[0]))
                self.assertEqual(pixels[-3:], bytes.fromhex(maps.LAND[-1]))
            else:
                self.assertIn('未扫描', source)
                self.assertIn('径向逐米扫描', source)
                self.assertLess(top, bottom)
                blocks = svg.findall(SVG+'g/'+SVG+'rect')
                self.assertEqual(len(blocks), 18)
                for i, block in enumerate(blocks):
                    px = float(block.get('x')) + float(block.get('width'))/2
                    self.assertAlmostEqual(px, left + (right-left)*(i//6)/2, places=2)
                    self.assertEqual(block.get('fill'), maps.LAYER['LRWIAR'[i % 6]][1])
                    self.assertAlmostEqual(float(block.get('height')),
                                           (bottom-top)*[1, 2, 1, 1, 3, 2][i % 6]/10, places=2)

    def test_failed_grid_or_camera_does_not_replace_either_plate(self):
        maps.render_maps(self.root, self.site, self.grid)
        paths = [self.root/'terrain.svg', self.root/'profile.svg']
        original = [p.read_bytes() for p in paths]
        self.site['camera']['target_dv'] = -9
        with self.assertRaisesRegex(ValueError, 'camera'):
            maps.render_maps(self.root, self.site, self.grid)
        self.site['camera']['target_dv'] = 0
        self.grid[1]['ground'] = 'changed'
        with self.assertRaisesRegex(ValueError, 'differs'):
            maps.render_maps(self.root, self.site, self.grid)
        self.assertEqual([p.read_bytes() for p in paths], original)

    def test_flat_grid_and_saddle_contours(self):
        for row in self.grid:
            row['elevation'] = '13'
        terrain, _ = maps.plates(self.site, self.grid, self.digest)
        self.assertIn('同一高度', terrain)
        self.assertNotIn('nan', terrain.lower())
        # The same four edges must be joined differently across the saddle.
        odd = list(maps._contours([0, 3, 3, 0], 2, 30, 0, 0, [1]))
        even = list(maps._contours([0, 3, 3, 0], 2, 30, 0, 0, [2]))
        self.assertIn('M0.0,10.0L10.0,0.0', odd)
        self.assertIn('M20.0,0.0L30.0,10.0', even)

    def test_layer_footprints_follow_selected_category_and_skip_shared_edges(self):
        self.grid[0]['layers'] = 'C:-30:-30:-20|R:60:60:80'
        self.grid[1]['layers'] = 'R:60:60:90'
        for category, label, count in [('karst', '洞厅投影', 4), ('island', '悬岩投影', 6)]:
            self.site['category'] = category
            terrain, _ = maps.plates(self.site, self.grid, self.digest)
            self.assertIn(label, terrain)
            path = ET.fromstring(terrain).find(SVG+'path[@stroke-linecap="square"]')
            self.assertEqual(path.get('d').count('M'), count)

    def test_reject_incomplete_coarse_and_damaged_sections(self):
        for run in ('', '-3:R|-5', '8:R|8', '0:Z|3', '0:R|3:A'):
            with self.subTest(section=run), self.assertRaises(ValueError):
                self.grid[4]['section'] = run
                maps.plates(self.site, self.grid, self.digest)


if __name__ == '__main__':
    unittest.main()
