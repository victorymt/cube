#!/usr/bin/env python3
"""Offline camera planning and deterministic, replayable survey DSL.

Small synthetic grids exercise spherical geometry, actual neighbouring faces,
water and overhangs. These tests never create screenshots or review records.
"""
import json
import math
from pathlib import Path
import re
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/survey'))
import photography as photo
import sample


def fixture(radius=5, step=128, *, seam=False):
    """Measured-row format. Follow +X U-minus across the edge into +Z."""
    half = sample.FACE_SIZE//2
    u0 = 0 if seam else half
    site = dict(seed=4294967295, face=0, u=u0, v=half, radius=radius, step=step, category='plain')
    grid = []
    for j in range(-radius, radius+1):
        for i in range(-radius, radius+1):
            u, v = u0 + step*i, half + step*j
            face = 4 if u < 0 else 0
            u %= sample.FACE_SIZE
            a, b = u+.5-half, v+.5-half
            point = (a, -b, half) if face == 4 else (half, -b, -a)
            x, y, z = (c*166886.546875/math.hypot(*point) for c in point)
            row = dict.fromkeys(sample.FIELDS, '0')
            row.update(seed=str(site['seed']), face=str(face), u=str(u), v=str(v),
                       du=str(i*step), dv=str(j*step), x=str(x), y=str(y), z=str(z),
                       elevation='100.25', sea_level='80', layers='', water_level='',
                       section='0:R|101' if j == 0 else '', landform='upland')
            grid.append(row)
    return site, grid


def planned(**kwargs):
    site, grid = fixture(**kwargs)
    site['camera'] = photo.plan_camera(site, grid)
    return site


class CameraGeometry(unittest.TestCase):
    def test_replayable_eye_and_framing(self):
        site, grid = fixture()
        view = photo.plan_camera(site, grid)
        self.assertEqual(view, photo.plan_camera(site, grid))
        self.assertEqual(view, json.loads(json.dumps(view, allow_nan=False)))
        self.assertGreaterEqual(view['fov'], 38)
        self.assertLessEqual(view['fov'], 78)
        self.assertGreater(view['ray_samples'], 0)
        self.assertGreater(view['min_clearance_m'], 0)
        radial = math.floor(view['elevation'] + view['altitude'])
        self.assertAlmostEqual(view['position'][1], radial + 1.55, places=3)
        d = [b-a for a,b in zip(view['position'], view['target'])]
        self.assertAlmostEqual(math.hypot(*d), 1024, delta=.01)
        self.assertAlmostEqual(math.atan2(d[0], d[2]), view['yaw'], places=5)
        self.assertAlmostEqual(math.atan2(d[1], math.hypot(d[0],d[2])), view['pitch'], places=5)

    def test_camera_across_cube_edge_uses_real_bearing_and_address(self):
        site, grid = fixture(seam=True)
        # Only the +Z perimeter has headroom. The camera must use that
        # neighbouring face and face an actual +X summit across the fold.
        site['category'] = 'mountain'
        for row in grid:
            if int(row['face']) == 0:
                row['elevation'] = '500' if row['du'] == row['dv'] == '0' else '100.25'
                if max(abs(int(row[k])) for k in ('du', 'dv')) == site['step']*site['radius']:
                    row['layers'] = 'R:110:110:16000'
        view = photo.plan_camera(site, grid)
        self.assertEqual(view['face'], 4)
        self.assertEqual(view['u'], sample.FACE_SIZE + view['du'])
        self.assertEqual(view['aim']['face'], 0)
        self.assertEqual((view['target_du'],view['target_dv']), (0,0))
        # True geographic initial bearing derived independently from lat/lon.
        def location(ref):
            row = next(r for r in grid if int(r['du']) == ref['du'] and int(r['dv']) == ref['dv'])
            x,y,z = (float(row[k]) for k in 'xyz')
            return math.atan2(z,x), math.atan2(y,math.hypot(x,z))
        lon, lat = location(view)
        end_lon, end_lat = location(view['aim'])
        self.assertAlmostEqual(view['position'][0], lon*1048576/math.tau, delta=.01)
        self.assertAlmostEqual(view['position'][2], lat*1048576/math.tau, delta=.01)
        yaw = math.atan2(math.sin(end_lon-lon)*math.cos(end_lat),
                         math.cos(lat)*math.sin(end_lat)-math.sin(lat)*math.cos(end_lat)*math.cos(end_lon-lon))
        self.assertAlmostEqual(yaw, view['yaw'], places=8)

    def test_bulge_occludes_a_long_level_sight_line(self):
        _, grid = fixture(radius=1, step=4096)
        points = {(p.i,p.j):p for p in (photo._point(row,4096) for row in grid)}
        a,b = points[-1,0], points[1,0]
        cosine = photo._dot(a.up,b.up)
        path = photo._path(points,a,b,cosine,math.sqrt(1-cosine**2))
        self.assertLess(photo._clearance(path,160,160), 0)
        self.assertGreater(photo._clearance(path,220,220), 0)

    def test_water_and_independent_rock_occlude_but_gap_stays_open(self):
        _, grid = fixture()
        row = dict(grid[0], elevation='-20', ocean_depth='100', layers='C:-100:-60:-40|R:240:240:300')
        p = photo._point(row,128)
        self.assertLess(p.clearance(74),0)
        self.assertGreater(p.clearance(170),0)
        self.assertLess(p.clearance(247),0)
        self.assertGreater(p.clearance(340),0)
        lake = photo._point(dict(row, ocean_depth='0', surface_water='1',water_level='125'),128)
        self.assertLess(lake.clearance(120), 0)

    def test_column_tops_match_terrain_cube_integer_rules(self):
        _, grid = fixture()
        # TerrainCubeBlock uses lroundf for the bed. Both it and the
        # inclusive water block must be cleared at their upper boundary.
        for h, expected in [('100.5',102), ('-100.5',-100), ('-100.49',-99), ('100.49',101)]:
            with self.subTest(elevation=h):
                p = photo._point(dict(grid[0], elevation=h),128)
                self.assertEqual(p.surface,expected)
        lake = dict(grid[0], elevation='30', surface_water='1', water_level='130.25')
        self.assertEqual(photo._point(lake,128).surface,131)
        ocean = dict(grid[0], elevation='-20', ocean_depth='100')
        self.assertEqual(photo._point(ocean,128).surface,81)
        confluence = dict(ocean, surface_water='1', water_level='70')
        self.assertEqual(photo._point(confluence,128).surface,81)

    def test_ambiguous_diagonal_samples_both_sides(self):
        _, grid = fixture(radius=1)
        points = {(p.i,p.j):p for p in (photo._point(row,128) for row in grid)}
        a,b = points[-1,0], points[1,1]
        cosine = photo._dot(a.up,b.up)
        path = photo._path(points,a,b,cosine,math.sqrt(1-cosine**2))
        self.assertEqual({(p.i,p.j) for p,_,_ in path}, {(0,0),(0,1)})

    def test_subject_uses_the_surveyed_feature(self):
        for category, columns in (
            ('island', dict(layers='R:220:220:380')),
            ('ice', dict(ice_depth='50')),
            ('karst', dict(layers='C:-10:20:90')),
            ('coast', dict(elevation='10', ocean_depth='70')),
            ('lake', dict(landform='lake', surface_water='1', water_level='115')),
        ):
            with self.subTest(category=category):
                site, grid = fixture()
                site['category'] = category
                with self.assertRaises(photo.NoViewError):
                    photo.plan_camera(site,grid)
                feature = grid[len(grid)//2 + 1]
                feature.update(columns)
                view = photo.plan_camera(site,grid)
                self.assertEqual((view['target_du'],view['target_dv']), (128,0))
                self.assertEqual(view['aim']['u'], int(feature['u']))
                if category == 'island':
                    self.assertEqual(view['aim']['radial'],300)

    def test_no_view_and_invalid_grids_are_distinct(self):
        with self.assertRaises(photo.NoViewError):
            photo.plan_camera(*fixture(radius=1,step=1))
        site, grid = fixture()
        for field,value in [('seed','22'), ('du','16'), ('y','nan'), ('layers','R:0:10:20'), ('x','1')]:
            with self.subTest(field=field), self.assertRaises(ValueError) as err:
                photo.plan_camera(site, [dict(grid[0], **{field:value}), *grid[1:]])
            self.assertNotIsInstance(err.exception, photo.NoViewError)


class Replay(unittest.TestCase):
    def test_deterministic_batches_and_load_gates(self):
        site = planned()
        scene = photo.scene_text([site])
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'camera.dsl'
            photo.write_scene(path, site)
            self.assertEqual(path.read_bytes(), scene.encode())
        batch = photo.scene_text([site,planned(seam=True)])
        self.assertEqual(batch.count('world seed 4294967295\n'),1)
        for cmd in ['photo on', 'photo off', 'screenshot']:
            self.assertEqual(batch.splitlines().count(cmd),2)
        self.assertTrue(batch.endswith('exit 0\n'))
        self.assertTrue(all(len(line)<1024 for line in batch.splitlines()))
        self.assertLess(scene.index('landscape_shadows > 0'), scene.index('photo on'))
        self.assertLess(scene.index('photo on'),scene.index('camera.surface_ready'))
        for gate in ('!camera.inside_solid','!camera.hud_visible','far_published > 0',
                     'stream.cube.visual_ready','live_pending == 0','shadow_target_lod_missing_sections == 0',
                     'main_target_lod_missing_sections == 0','landscape_pending == 0'):
            self.assertLess(scene.index(gate),scene.index('screenshot'))
        fields = (ROOT/'src/app/game_debug_render.c').read_text()
        for field in set(re.findall(r'render\.coverage\.(\w+)', scene)):
            self.assertIn(f'RENDER_COVERAGE_NUMBER("{field}"', fields)

    def test_reject_wrong_world_and_unsafe_parameters(self):
        site = planned()
        for batch in [[],[site,dict(site,seed=4)], [dict(site,seed=True)], [dict(site,seed=0)]]:
            with self.assertRaises(ValueError): photo.scene_text(batch)
        for key, value in [('weather','clear\nexit 0'),('pitch',math.nan),('fov',150),
                           ('time',0),('altitude',math.inf),('u',sample.FACE_SIZE),('v',True)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                photo.scene_shot(dict(site,camera=dict(site['camera'],**{key:value})))


if __name__ == '__main__':
    unittest.main()
