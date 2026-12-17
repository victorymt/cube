#!/usr/bin/env python3
"""CPU survey CLI, ranking and restart tests. Run after make modules."""
import csv
import fcntl
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/survey'))
import maps
import photography
import rank
import sample
import survey


def run(output, action, *options):
    return survey.run(survey._parser().parse_args([action, '--out', str(output), *map(str, options)]))


class Commands(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='survey args ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)/'out'

    def test_budget_without_engine_or_output(self):
        with patch.object(sample, 'build_probe', side_effect=AssertionError):
            plan = run(self.root, 'scan', '--dry-run')
            self.assertEqual(plan['seeds'], [1234, sample.DEFAULT_SEED])
            self.assertEqual(plan['faces'], list(range(6)))
            self.assertEqual(plan['parameters']['column_limit'], 12*23**2 + 12*41**2)
            for args in [
                ['--seed', 0, '--seed', sample.DEFAULT_SEED], ['--seed', -1], ['--seed', 1 << 32],
                ['--face', 6], ['--face', 0, '--face', 0], ['--coarse-radius', 0],
                ['--coarse-radius', 4, '--coarse-step', 32768], ['--step', 0],
                ['--radius', 97], ['--radius', 20, '--step', 65535], ['--keep', 0],
                ['--refine', 129], ['--refine', 5], ['--max-columns', 1_000_001],
                ['--max-columns', plan['parameters']['column_limit']-1],
            ]:
                with self.subTest(args=args), self.assertRaises(ValueError):
                    run(self.root, 'scan', *args)
        self.assertFalse(self.root.exists())

    def test_exclusive_writers_and_live_routing(self):
        self.root.mkdir()
        fd = os.open(self.root, os.O_RDONLY | os.O_DIRECTORY)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX)
            with self.assertRaisesRegex(ValueError, 'another survey'):
                run(self.root, 'scan')
        finally:
            os.close(fd)
        call = Mock()
        with patch.dict(sys.modules, live=Mock(capture=call)):
            run(self.root, 'live', '--id', 'a', '--id', 'b', '--resolution', '960x540')
            call.assert_called_once_with(self.root.resolve(), binary=sample.ROOT/'build/normal/voxelcraft',
                                         resolution='960x540', timeout=900, ids=['a', 'b'])

    def test_collection_order_locks_and_output(self):
        self.root.mkdir()
        first, second = self.root.with_name('first'), self.root.with_name('second')
        first.mkdir()
        second.mkdir()
        alias = self.root.with_name('alias')
        alias.symlink_to(first, target_is_directory=True)
        output = self.root.with_name('collected.html')
        options = ('--include', second, '--include', alias, '--html', output)
        publish = Mock()
        with patch.dict(sys.modules, book=Mock(build_book=publish)):
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                run(self.root, 'book', *options, '--include', first)
            with self.assertRaisesRegex(ValueError, 'included survey'):
                run(self.root, 'book', '--include', first, '--html', first/'atlas.html')
            fd = os.open(first, os.O_RDONLY | os.O_DIRECTORY)
            try:
                fcntl.flock(fd, fcntl.LOCK_EX)
                with self.assertRaisesRegex(ValueError, 'another survey'):
                    run(self.root, 'book', *options)
                publish.assert_not_called()
                fcntl.flock(fd, fcntl.LOCK_SH)
                run(self.root, 'book', *options)
                publish.assert_called_once_with(self.root.resolve(), output,
                                                include=(second.resolve(), first.resolve()))
            finally:
                os.close(fd)
            run(self.root, 'book')
            publish.assert_called_with(self.root.resolve(), self.root.resolve()/'atlas.html', include=())


class Ranking(unittest.TestCase):
    def setUp(self):
        self.grid = [dict(face=0, seed=12, u=i % 3, v=i//3, du=i % 3 - 1, dv=i//3 - 1,
                          x=i % 3, y=i//3, z=0, grade=0, slope=0, elevation=1, layers='',
                          ocean_depth='0', water_level='', landform='plain', ice_depth='0',
                          sea_level='0') for i in range(9)]
        self.middle = self.grid[4]

    def test_visible_relief_and_layers(self):
        self.assertEqual(rank.describe(self.grid)['score'], 0)
        self.middle.update(ocean_depth='700', elevation=-700)
        coast = rank.describe(self.grid)
        self.assertEqual(coast['category'], 'coast')
        self.assertEqual(coast['metrics']['relief'], 701)
        self.assertEqual(coast['metrics']['visible_relief'], 1)
        self.middle.update(water_level='3')
        self.assertEqual(rank.describe(self.grid)['metrics']['visible_relief'], 2)
        self.middle.update(ocean_depth='0', landform='lake')
        self.assertEqual(rank.describe(self.grid)['category'], 'lake')
        self.middle.update(water_level='', elevation=10, ice_depth='2')
        self.assertEqual(rank.describe(self.grid)['category'], 'ice')
        self.middle.update(layers='C:-25:-18:-10')
        self.assertEqual(rank.describe(self.grid)['category'], 'karst')
        self.middle.update(layers='C:-25:-18:-10|R:75:75:81')
        island = rank.describe(self.grid)
        self.assertEqual(island['category'], 'island')
        self.assertEqual(island['metrics']['gallery_fraction'], 1/9)
        self.assertEqual(island['metrics']['island_fraction'], 1/9)

    def test_opposing_walls_and_bounded_ties(self):
        leads = rank.prospects(self.grid)
        self.assertEqual([r['id'] for r in leads], sorted(rank._identity(r)['id'] for r in self.grid)[:4])
        self.grid[3].update(elevation=5001, grade=3)
        self.grid[5].update(elevation=4501, grade=2.5)
        gorge = rank.describe(self.grid)
        self.assertEqual(gorge['category'], 'gorge')
        self.assertEqual(gorge['metrics']['wall_depth'], 4500)
        self.assertEqual(gorge['points'], dict(exposure=40, spread=20, grade=12, wall=8, feature=20))
        self.assertEqual(gorge['score'], 100)
        self.grid[1].update(elevation=4501)
        self.grid[7].update(elevation=4501)
        self.assertEqual(rank.describe(self.grid)['category'], 'mountain')

    def test_seam_exclusion_and_diversity(self):
        peak = dict(id='a', score=90, seed=1, face=0, category='mountain', xyz=(0, 0, 0))
        seam = dict(peak, id='b', face=2, score=89, xyz=(0, 1, 1))
        other = dict(seam, id='c', seed=2, score=88)
        coast = dict(peak, id='d', category='coast', score=15, xyz=(0, 0, 30))
        self.assertEqual(rank.shortlist([other, seam, coast, peak], 5, 10), [peak, coast, other])
        self.assertEqual(rank.choose([other, seam], [peak]), other)
        self.assertEqual(rank.choose([dict(peak, id='z'), peak], []), peak)


class Pipeline(unittest.TestCase):
    options = ('--seed', 1234, '--face', 0, '--coarse-radius', 3,
               '--radius', 4, '--step', 96, '--refine', 2, '--keep', 2)

    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory(prefix='survey engine ')
        cls.addClassCleanup(tmp.cleanup)
        cls.base = Path(tmp.name)
        cls.probe = sample.build_probe()
        with patch.object(sample, 'build_probe', return_value=cls.probe):
            cls.proof = run(cls.base, 'scan', *cls.options)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='survey recovery ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)/'scan'
        shutil.copytree(self.base, self.root)
        self.output = self.root.with_name('new')
        self.manifest = self.root/'manifest.json'
        no_sample = patch.object(sample, 'sample', side_effect=AssertionError('unexpected resampling'))
        no_sample.start()
        self.addCleanup(no_sample.stop)

    def test_engine_and_completed_run(self):
        self.assertEqual(self.proof['candidates'], 2)
        self.assertEqual(self.proof['sample_columns'], 162)
        self.assertEqual(self.proof['profile_columns'], 18)
        data = json.loads(self.manifest.read_bytes())
        self.assertEqual(data['summary']['columns'], 211)
        self.assertEqual([s['rank'] for s in data['candidates']], [1, 2])
        with patch.object(sample, 'build_probe', return_value=self.probe):
            self.assertEqual(run(self.root, 'scan', *self.options), self.proof)
            with self.assertRaisesRegex(ValueError, 'different scan'):
                run(self.root, 'scan', *self.options, '--step', 42)
            grid = self.root/data['candidates'][0]['files']['grid']
            grid.write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'SHA-256'):
                run(self.root, 'scan', *self.options)

    def test_offline_replan_and_recovery(self):
        original = self.manifest.read_bytes()
        with (patch.object(sample, 'build_probe', side_effect=AssertionError),
              patch.object(maps, 'render_maps', side_effect=RuntimeError('interrupted')),
              self.assertRaisesRegex(RuntimeError, 'interrupted')):
            run(self.output, 'replan', '--source', self.root)
        self.assertFalse((self.output/'manifest.json').exists())
        self.assertEqual(len(list(self.output.glob('*/*/receipt.json'))), 3)
        victim = self.root/'live.json'
        victim.write_bytes(b'original')
        (self.output/'ranking.csv').symlink_to(victim)
        for folder in (self.output/'sites').iterdir():
            (folder/'camera.dsl').symlink_to(victim)
        with patch.object(sample, 'build_probe', side_effect=AssertionError):
            self.assertEqual(run(self.output, 'replan', '--source', self.root), self.proof)
        self.assertFalse((self.output/'live.json').exists())
        self.assertEqual(victim.read_bytes(), b'original')
        self.assertEqual(self.manifest.read_bytes(), original)
        self.assertEqual((self.output/'manifest.json').read_bytes(), original)

    def test_completed_scan_replays_every_grid_without_writing(self):
        args = ('replan', '--source', self.root, '--keep', 1)
        expected = run(self.output, *args)
        files = {p: (p.read_bytes(), p.stat().st_mtime_ns)
                 for p in self.output.rglob('*') if p.is_file()}
        with (patch.object(sample, 'build_probe', side_effect=AssertionError),
              patch.object(maps, 'render_maps', side_effect=AssertionError)):
            self.assertEqual(run(self.output, *args), expected)
        self.assertEqual(files, {p: (p.read_bytes(), p.stat().st_mtime_ns)
                                 for p in self.output.rglob('*') if p.is_file()})
        coarse = next((self.output/'coarse').iterdir())
        spare = next(f for f in (self.output/'sites').iterdir() if not (f/'camera.dsl').exists())
        for target in (coarse/'terrain.csv', spare/'probe.log', self.output/'ranking.csv',
                       self.root/coarse.relative_to(self.output)/'terrain.csv'):
            previous = target.read_bytes()
            target.write_bytes(b'corrupted')
            with self.subTest(target=target), self.assertRaises(ValueError):
                run(self.output, *args)
            self.assertEqual(target.read_bytes(), b'corrupted')
            target.write_bytes(previous)
        for key in ('summary', 'coarse', 'site.coarse'):
            manifest = self.output/'manifest.json'
            data = json.loads(files[manifest][0])
            if key == 'site.coarse':
                data['candidates'][0]['coarse']['du'] += 1
            else:
                data[key] = None
            manifest.write_text(json.dumps(data))
            with self.subTest(key=key), self.assertRaises(ValueError):
                run(self.output, *args)
            manifest.write_bytes(files[manifest][0])
        (spare/'receipt.json').unlink()
        with self.assertRaisesRegex(ValueError, 'missing survey receipt'):
            run(self.output, *args)
        self.assertFalse((spare/'receipt.json').exists())

    def test_probe_position_checked_even_when_receipt_is_rehashed(self):
        directory = next((self.root/'coarse').iterdir())
        anchor = directory/'anchor.dsl'
        anchor.write_text('surface address 0 12 34 0 0 0\n')
        receipt = directory/'receipt.json'
        data = json.loads(receipt.read_bytes())
        data['sha256']['anchor'] = survey._hash(anchor)
        receipt.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, 'anchor'):
            run(self.output, 'replan', '--source', self.root)
        self.assertFalse((self.output/'manifest.json').exists())

    def test_interrupted_scan_preserves_edited_camera(self):
        self.manifest.unlink()
        scene = next(self.root.glob('sites/*/camera.dsl'))
        scene.write_bytes(b'# edited camera\n')
        with (patch.object(sample, 'build_probe', return_value=self.probe),
              self.assertRaisesRegex(ValueError, 'changed output after interruption')):
            run(self.root, 'scan', *self.options)
        self.assertEqual(scene.read_bytes(), b'# edited camera\n')
        self.assertFalse(self.manifest.exists())

    def test_skip_blocked_view(self):
        plan = photography.plan_camera
        first = json.loads(self.manifest.read_bytes())['candidates'][0]['id']

        def reject(site, grid):
            if site['id'] == first:
                raise photography.NoViewError('occluded')
            return plan(site, grid)

        with patch.object(photography, 'plan_camera', side_effect=reject):
            proof = run(self.output, 'replan', '--source', self.root, '--keep', 1)
        self.assertEqual(proof['candidates'], 1)
        with (self.output/'ranking.csv').open(newline='') as stream:
            rows = {row['status']: row for row in csv.DictReader(stream)}
        self.assertEqual(rows['blocked']['reason'], 'occluded')
        self.assertEqual(rows['planned']['priority'], '1')

    def test_reject_invalid_plans_and_corrupt_cache(self):
        plan = self.root/'plan.json'
        saved = json.loads(plan.read_bytes())
        for bad in ([], {}, dict(saved, probe_sha256='bad'),
                    dict(saved, parameters=dict(saved['parameters'], keep=True))):
            plan.write_text(json.dumps(bad))
            with self.assertRaises(ValueError):
                run(self.output, 'replan', '--source', self.root)
        self.assertFalse(self.output.exists())
        plan.write_text(json.dumps(saved))
        with self.assertRaisesRegex(ValueError, 'separate'):
            run(self.root/'new', 'replan', '--source', self.root)
        grid = next(self.root.glob('coarse/*/terrain.csv'))
        grid.write_bytes(b'broken')
        with self.assertRaisesRegex(ValueError, 'changed survey evidence'):
            run(self.output, 'replan', '--source', self.root)
        self.assertFalse(list(self.output.glob('*/*/receipt.json')))
        self.assertFalse((self.output/'manifest.json').exists())


if __name__ == '__main__':
    unittest.main()
