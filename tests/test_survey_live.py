"""Offline regression for the GPU handoff. The simulated runner is never published."""
from contextlib import redirect_stdout
import io
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zlib


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/survey'))
import live


def png(width, height, color):
    def chunk(name, data):
        return (struct.pack('>I', len(data)) + name + data +
                struct.pack('>I', zlib.crc32(name + data)))
    row = b'\x00' + bytes([color, 0, 0, 255]) * width
    return (b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(row * height)) + chunk(b'IEND', b''))


def write_json(path, doc):
    path.write_text(json.dumps(doc))


def read_json(path):
    return json.loads(path.read_text())


def write_fields(path, fields):
    path.write_text(''.join(f'{k}={v}\n' for k, v in fields.items()))


class SurveyLive(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.manifest = self.root / 'manifest.json'
        self.index = self.root / 'live.json'
        self.review = self.root / 'review.json'
        self.selected = self.root / 'photographs.json'
        self.calls = []
        self.fail = None
        self.sites = []
        for i, seed in enumerate([1, 4294967295, 1], 1):
            camera = dict(face=2, u=i, v=9000, du=8, dv=0, altitude=50, position=[i, 151.55, 3],
                          target=[i, 151.55, 1027], elevation=100.25, time=.5,
                          yaw=0, pitch=0, fov=42, weather='clear')
            d = Path('sites') / f's{i}'
            site = dict(id=d.name, seed=seed, camera=camera,
                        files=dict(scene=str(d / 'camera.dsl'), grid=str(d / 'terrain.csv')))
            (self.root / d).mkdir(parents=True)
            grid = self.root / d / 'terrain.csv'
            grid.write_text(f'{seed},2,{i},9000,100.25\n')
            site['sha256'] = dict(grid=live._digest(grid))
            (self.root / d / 'camera.dsl').write_text(live.scene_text([site]))
            self.sites.append(site)
        write_json(self.manifest, dict(version=1, candidates=self.sites))
        # Full CPU terrain, section, map and placement checks have their own tests.
        preflight = mock.patch.object(live, 'verify', side_effect=lambda root:
                                     dict(manifest_sha256=live._digest(root/'manifest.json')))
        self.preflight = preflight.start()
        self.addCleanup(preflight.stop)
        runner = mock.patch.object(live.subprocess, 'run', side_effect=self.launch)
        runner.start()
        self.addCleanup(runner.stop)
        lease = mock.patch.dict(os.environ, CUBE_GPU_LEASE='', CUBE_CPU_LEASE='')
        lease.start()
        self.addCleanup(lease.stop)
        output = redirect_stdout(io.StringIO())
        output.__enter__()
        self.addCleanup(output.__exit__, None, None, None)

    def launch(self, cmd, cwd, env):
        self.assertEqual(cwd, ROOT)
        self.assertTrue(Path(env['XDG_CACHE_HOME']).is_dir())
        self.assertEqual(cmd[:4], ['./dev', 'gpu', 'run', '--mode'])
        self.assertEqual(cmd[7:9], ['--', 'scripts/run-scene.sh'])
        self.assertEqual(cmd.count('gpu'), 1)
        self.assertIn('--no-trace', cmd)

        def arg(option):
            return cmd[cmd.index(option)+1]

        run = arg('--run-dir')
        scene = arg('--scene-file').read_text()
        seed = int(re.search(r'^world seed (\d+)$', scene, re.M)[1])
        places = re.findall(r'^surface address 2 (\d+) ', scene, re.M)
        self.calls.append((seed, places, arg('--mode')))
        self.assertEqual(scene.splitlines().count('start'), 1)
        self.assertEqual(scene.splitlines().count('screenshot'), len(places))
        if self.fail == seed:
            return subprocess.CompletedProcess(cmd, 124)
        shots = run / 'screenshots'
        shots.mkdir(parents=True)
        (run / 'scene.dsl').write_text(scene)
        resolution = arg('--resolution')
        width, height = map(int, resolution.split('x'))
        write_fields(run / 'manifest.txt', dict({'format.version': 2}, format='voxelcraft-run', ok='true', status=0,
                    resolution=resolution, framebuffer=resolution, render_environment='hardware',
                    renderer='test-fixture', window_mode='hidden', capture_count=len(places),
                    report_count=len(places)))
        log = ['DEBUG_CONTROL terrain selected=varied', f'DEBUG_CONTROL world seed selected={seed}',
               f'DEBUG_CONTROL start ok seed={seed}', 'DEBUG_CONTROL hud debug enabled=0',
               'DEBUG_CONTROL hud visible=0']
        for frame, u in enumerate(places, 1):
            # Reverse filenames deliberately. Only the log gives real capture order.
            stem = f'test-{99-frame}'
            image = f'screenshots/{stem}.png'
            log.extend([f'DEBUG_CONTROL surface address ok face=2 u={u} v=9000 radial=150 '
                        f'altitude=50.000000 sample_elevation=100.250000 position={u},150,3',
                        f'DEBUG_CONTROL capture ok png={image} report=screenshots/{stem}.txt'])
            (run / image).write_bytes(png(width, height, int(u)))
            write_fields(shots / (stem + '.txt'), {
                'format': 'voxelcraft-screenshot-debug', 'format.version': 20, 'image.path': image,
                'world.seed': seed, 'world.surface_id': 0, 'world.dimension': 'home',
                'capture.frame_id': frame, 'camera.photo': 'true', 'camera.inside_solid': 'false',
                'camera.third_person': 'false', 'render.debug_mode': 'final',
                'camera.light': 1, 'camera.fog': 0, 'camera.exposure': 0, 'chunks.frame_id': frame,
                'camera.position': f'{u},151.55,3', 'player.position': f'{u},150,3',
                'camera.target': f'{u},151.55,1027', 'camera.fov_y_degrees': '42',
                'world.day_time': .5, 'weather.phenomenon': 'Clear',
                'streaming.surface_ready': 'true', 'coverage.cube.visual_ready': 'true',
                'coverage.cube.available': 'true', 'coverage.cube.active': 'true',
                'coverage.cube.local_terrain_ready': 'true', 'coverage.cube.pending': 0,
                'coverage.cube.missing': 0, 'coverage.cube.target_lod_missing_sections': 0,
                # Published counts include standby leaves. Active patches can be fewer.
                'render.coverage.far_patches': 185, 'render.coverage.far_published': 200,
                'render.coverage.far_resident': 202,
                'render.coverage.far_draws': 32, 'coverage.cube.observation_sequence': frame,
                'render.coverage.observation_sequence': frame,
                **{'render.coverage.' + key: 0 for key in live.ZERO}})
        (run / 'game.log').write_text('\n'.join(log + ['DEBUG_SCRIPT exit code=0']))
        return subprocess.CompletedProcess(cmd, 0)

    def record(self, ids=(), resolution='320x240'):
        live.capture(self.root, binary=Path(sys.executable), ids=ids, resolution=resolution)

    def decide(self, keep=('s1',)):
        review = read_json(self.review)
        for item in review['decisions']:
            keep_it = item['id'] in keep
            item.update(decision='select' if keep_it else 'reject', reason='清晰' if keep_it else '遮挡',
                        title='峡谷')
        write_json(self.review, review)

    def test_group_and_review(self):
        self.record()
        self.assertEqual(self.calls, [(1, ['1', '3'], 'preview'), (4294967295, ['2'], 'preview')])
        self.assertEqual([x['id'] for x in read_json(self.index)['photographs']], ['s1', 's3', 's2'])
        with self.assertRaises(ValueError):
            live.select(self.root)
        self.assertFalse(self.selected.exists())
        self.decide()
        live.select(self.root)
        self.record()
        self.assertEqual(len(self.calls), 2)
        photo, = live.verify_review(self.root)['photographs']
        self.assertEqual((photo['id'], photo['reason'], photo['title']), ('s1', '清晰', '峡谷'))
        self.assertTrue(photo['photo'].endswith('/test-98.png'))
        self.decide(())
        with self.assertRaisesRegex(ValueError, 'selection changed'):
            live.verify_review(self.root)
        live.select(self.root)
        self.assertEqual(live.verify_review(self.root)['photographs'], [])

    def test_resume_and_preflight(self):
        self.fail = 4294967295
        with self.assertRaisesRegex(ValueError, 'capture failed'):
            self.record()
        self.assertFalse(self.index.exists())
        self.assertFalse(self.review.exists())
        self.fail = None
        self.record()
        self.assertEqual([item[0] for item in self.calls], [1, 4294967295, 4294967295])
        with self.assertRaisesRegex(ValueError, 'different capture plan'):
            self.record(['s1'])
        self.assertEqual(len(self.calls), 3)

    def test_reuse_finished_seed_if_another_seed_dropped_after_failure(self):
        self.fail = 4294967295
        with self.assertRaisesRegex(ValueError, 'capture failed'):
            self.record()
        self.record(['s1', 's3'])
        self.assertEqual(len(self.calls), 2)
        self.decide(('s1', 's3'))
        doc = read_json(self.review)
        doc['decisions'].reverse()
        write_json(self.review, doc)
        live.select(self.root)
        self.assertEqual([p['id'] for p in live.verify_review(self.root)['photographs']], ['s3', 's1'])

    def test_shortlist_exclusive(self):
        self.record(['s2'], '1280x721')
        self.assertEqual(self.calls, [(4294967295, ['2'], 'exclusive')])
        for key in ('CUBE_GPU_LEASE', 'CUBE_CPU_LEASE'):
            with mock.patch.dict(os.environ, {key: '1'}), self.assertRaisesRegex(ValueError, 'leases'):
                self.record()
        self.assertEqual(len(self.calls), 1)

    def test_reject_linked_or_orphaned_outputs_before_launch(self):
        for path in (self.index, self.review, self.selected):
            path.symlink_to(self.root / 'absent')
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.record()
            path.unlink()
        write_json(self.review, {'version': 1, 'decisions': []})
        with self.assertRaises(ValueError):
            self.record()
        self.assertFalse(self.calls)

    def test_reject_linked_indexes_and_preserve_unrelated_selection(self):
        self.record()
        self.decide()
        live.select(self.root)
        for path in (self.index, self.review, self.selected, *self.root.glob('live/*/take.json')):
            original = path.rename(path.with_suffix('.saved'))
            path.symlink_to(original)
            with self.subTest(path=path), self.assertRaises(ValueError):
                live.verify_review(self.root)
            with self.assertRaises(ValueError):
                live.select(self.root)
            self.assertTrue(path.is_symlink())
            original.replace(path)
        for unrelated in ({'version': 1, 'family': 'archive'},
                          {'version': 1, 'photographs': [{'id': 'personal'}]},
                          {'version': 1, 'photographs': [], 'extra': 'owned'}):
            write_json(self.selected, unrelated)
            with self.assertRaises(ValueError):
                live.select(self.root)
            self.assertEqual(read_json(self.selected), unrelated)
        self.assertEqual(len(self.calls), 2)

    def test_do_not_queue_invalid_inputs(self):
        for names in [['bad'], ['s1', 's1']]:
            with self.assertRaises(ValueError):
                self.record(names)
        with self.assertRaises(ValueError):
            self.record(resolution='640x0')
        (self.root / 'sites/s2/camera.dsl').write_text('exit 0\n')
        with self.assertRaisesRegex(ValueError, 'camera DSL'):
            self.record()
        self.preflight.side_effect = ValueError('invalid terrain')
        with self.assertRaisesRegex(ValueError, 'invalid terrain'):
            self.record()
        self.assertFalse(self.calls)

    def test_capture_identity_and_visibility(self):
        self.record()
        row = read_json(self.index)['photographs'][0]
        self.decide()
        self.maxDiff = None
        cases = [('log', 'selected=1', 'selected=12'), ('log', 'u=1 ', 'u=2 '),
                 ('log', 'radial=150', 'radial=151'), ('log', 'elevation=100', 'elevation=90'),
                 ('manifest', 'hardware', 'software'), ('report', 'world.seed=1', 'world.seed=10'),
                 ('report', 'camera.position=1', 'camera.position=3'),
                 ('report', 'camera.inside_solid=false', 'camera.inside_solid=true'),
                 ('report', 'camera.target=1', 'camera.target=2'),
                 ('report', 'camera.fov_y_degrees=42', 'camera.fov_y_degrees=53'),
                 ('report', 'world.day_time=0.5', 'world.day_time=nan'),
                 ('report', 'render.coverage.observation_sequence=1', 'render.coverage.observation_sequence=2'),
                 ('report', 'capture.frame_id=1', 'capture.frame_id=3'),
                 ('report', 'camera.photo=true', 'camera.photo=true\ncamera.photo=true'),
                 ('dsl', 'start', 'exit 0')]
        cases.extend(('report', f'{key}=0', f'{key}=1') for key in live.ZERO)
        for kind, old, new in cases:
            path = self.root / row[kind]
            source = path.read_text()
            self.assertIn(old, source)
            path.write_text(source.replace(old, new, 1))
            with self.subTest(kind=kind, old=old), self.assertRaises(ValueError):
                live.select(self.root)
            path.write_text(source)
        self.assertFalse(self.selected.exists())
        live.select(self.root)
        image = self.root / row['photo']
        data = image.read_bytes()
        for damaged in (data[:-1], data + b'X', png(321, 240, 0), png(320, 240, 42)):
            image.write_bytes(damaged)
            with self.assertRaises(ValueError):
                live.verify_review(self.root)
        self.assertEqual(len(self.calls), 2)

    def test_first_inspection_rejects_inconsistent_engine_outputs(self):
        # Exercise acceptance before the first hash receipt exists. A check
        # against an earlier recording would mask a missing semantic guard.
        self.record(['s1'])
        document = read_json(self.index)
        shot, = document['photographs']
        sites = self.sites[:1]
        def inspect():
            return live._inspect(self.root, (self.root / shot['log']).parent, sites,
                                 document['plan'], live.scene_text(sites))
        self.assertEqual(inspect(), [shot])
        cases = [('manifest', 'format.version=2', 'format.version=0'),
                 ('manifest', 'renderer=test-fixture', 'renderer=LLVMpipe (LLVM)'),
                 ('log', 'terrain selected=varied', 'terrain selected=flat'),
                 ('log', 'hud visible=0', 'hud visible=1'),
                 ('log', 'hud debug enabled=0', 'hud debug enabled=1'),
                 ('report', 'format.version=20', 'format.version=0'),
                 ('report', 'chunks.frame_id=1', 'chunks.frame_id=0'),
                 ('report', 'far_published=200', 'far_published=9999'),
                 ('report', 'far_draws=32', 'far_draws=201')]
        for key in ('active', 'available', 'local_terrain_ready'):
            cases.append(('report', f'coverage.cube.{key}=true', f'coverage.cube.{key}=false'))
        for key in ('pending', 'missing', 'target_lod_missing_sections'):
            cases.append(('report', f'coverage.cube.{key}=0', f'coverage.cube.{key}=1'))
        for key, value in [('light', 1), ('fog', 0), ('exposure', 0)]:
            cases.append(('report', f'camera.{key}={value}', f'camera.{key}=50'))
        for kind, old, new in cases:
            path = self.root / shot[kind]
            original = path.read_text()
            self.assertIn(old, original)
            path.write_text(original.replace(old, new, 1))
            with self.subTest(kind=kind, old=old), self.assertRaises(ValueError):
                inspect()
            path.write_text(original)
        self.assertEqual(inspect(), [shot])

    def test_reject_incomplete_or_detached_decisions(self):
        self.record()
        self.decide()
        for delta in (dict(photo_sha256='replaced'), dict(reason=' '), dict(decision='pending')):
            data = read_json(self.review)
            data['decisions'][1].update(delta)
            write_json(self.review, data)
            with self.assertRaises(ValueError):
                live.select(self.root)
            self.review.unlink()
            self.record()
            self.decide()
        data['decisions'].pop()
        write_json(self.review, data)
        with self.assertRaisesRegex(ValueError, 'incomplete review'):
            live.select(self.root)
        self.assertFalse(self.selected.exists())


if __name__ == '__main__':
    unittest.main()
