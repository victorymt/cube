#!/usr/bin/env python3
"""Corruption tests for the offline audit, using engine grids after make modules."""
import csv
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/survey'))
import maps
import photography
import rank
import sample
import verify


def write_site(root, seed, face, u, v, radius, step, index):
    folder = root/'sites'/f's{seed}-f{face}-u{u}-v{v}'
    csv_path = sample.sample(folder, seed, face, u, v, radius, step)
    grid = sample.read_grid(csv_path)
    site = dict(rank.describe(grid), rank=index, radius=radius, step=step)
    site['camera'] = photography.plan_camera(site, grid)
    photography.write_scene(folder/'camera.dsl', site)
    maps.render_maps(folder, site, grid)
    site['files'] = {k: (folder/name).relative_to(root).as_posix() for k, name in verify.FILES.items()}
    site['sha256'] = {k: hashlib.sha256((root/path).read_bytes()).hexdigest()
                      for k, path in site['files'].items()}
    return site


class SurveyAudit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sample.build_probe()
        tmp = tempfile.TemporaryDirectory(prefix='survey fixture ')
        cls.addClassCleanup(tmp.cleanup)
        cls.base = Path(tmp.name)
        # A detached island with flooded cavities, then a grid across +X/+Z.
        sites = [write_site(cls.base, 1234, 0, 43601, 24157, 3, 8, 1),
                 write_site(cls.base, sample.DEFAULT_SEED, 0, 0, 1032, 3, 32, 2)]
        doc = dict(version=1, seeds=[1234, sample.DEFAULT_SEED], faces=[0], candidates=sites)
        (cls.base/'manifest.json').write_text(json.dumps(doc))

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='relocated survey ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)/'survey'
        shutil.copytree(self.base, self.root)
        self.manifest = self.root/'manifest.json'
        self.doc = json.loads(self.manifest.read_bytes())
        self.site, self.edge = self.doc['candidates']

    def expect_failure(self, message):
        self.manifest.write_text(json.dumps(self.doc))
        with self.assertRaisesRegex(ValueError, message):
            verify.verify(self.root)

    def replace(self, site, key, before, after):
        # Refresh the hash too. A digest check on its own would pass.
        path = self.root/site['files'][key]
        data = path.read_bytes()
        self.assertIn(before, data)
        path.write_bytes(data.replace(before, after, 1))
        site['sha256'][key] = hashlib.sha256(path.read_bytes()).hexdigest()

    def test_relocated_evidence_never_runs_engine_or_writes(self):
        def files():
            return {p: p.stat().st_mtime_ns for p in self.root.rglob('*')}
        before = files()
        with patch('subprocess.Popen', side_effect=AssertionError('verification launched a process')):
            result = verify.verify(self.root)
            with self.assertRaises(FileNotFoundError):
                verify.verify(self.root, require_live=True)
        self.assertEqual(result['manifest_sha256'], hashlib.sha256(self.manifest.read_bytes()).hexdigest())
        self.assertEqual((result['candidates'], result['sample_columns'], result['profile_columns'],
                          result['photographs']), (2, 98, 14, 0))
        self.assertEqual(before, files())

    def test_before_publication(self):
        (self.root/'.pending').mkdir()
        staged = self.manifest.rename(self.root/'.pending'/'manifest.json')
        self.assertEqual(verify.verify(self.root, manifest=staged)['candidates'], 2)
        self.assertFalse(self.manifest.exists())
        with self.assertRaisesRegex(ValueError, 'published'):
            verify.verify(self.root, require_live=True, manifest=staged)
        with self.assertRaisesRegex(ValueError, 'root'):
            verify.verify(self.root, manifest=self.base/'manifest.json')

    def test_survey_plan_and_evidence_paths(self):
        self.doc.update(parameters=dict(radius=3, step=8), probe_sha256='a'*64)
        plan = {k: v for k, v in self.doc.items() if k != 'candidates'}
        (self.root/'plan.json').write_text(json.dumps(plan))
        self.manifest.write_text(json.dumps(self.doc))
        self.assertEqual(verify.verify(self.root)['candidates'], 2)
        with patch.dict(self.doc['parameters'], radius=3.0):
            self.expect_failure('survey plan')
        self.manifest.write_text(json.dumps(self.doc))
        for name in ('plan.json', 'photographs.json'):
            with self.subTest(name=name):
                path = self.root/name
                original = self.root.parent/name
                if path.exists():
                    path.rename(original)
                else:
                    original.write_text('not JSON')
                path.symlink_to(original)
                with self.assertRaisesRegex(ValueError, 'regular file'):
                    verify.verify(self.root, require_live=True)
                path.unlink()
                original.rename(path)

    def test_probe_stage_and_centre(self):
        folder = self.root/'coarse'
        site = dict(seed=1234, face=0, u=131072, v=131072, radius=1, step=8192)
        sample.sample(folder, **site, coarse=True)
        paths = dict(anchor=folder/'anchor.dsl', probe=folder/'probe.log')
        verify.check_probe(paths, site, coarse=True)
        with self.assertRaisesRegex(ValueError, 'stage'):
            verify.check_probe(paths, site)
        paths['anchor'].write_text('surface address 0 123 123 0 0 0\n')
        with self.assertRaisesRegex(ValueError, 'anchor'):
            verify.check_probe(paths, site, coarse=True)

    def test_semantic_changes_after_rehash(self):
        for key, old, new, error in (
            ('anchor', b'43601', b'43602', 'anchor'),
            ('probe', b'body=0', b'body=1', 'chunk'),
            ('probe', b'seed=1234', b'seed=999', 'parameters'),
            ('probe', b'finished verified', b'finished UNVERIFIED', 'verification'),
            ('probe', b'cube=', b'cube=999', 'mixed terrain'),
            ('scene', b'world seed 1234', b'world seed 4321', 'camera DSL'),
            ('map', b'</svg>', b'<rect/></svg>', 'map does not match'),
            ('profile', b'</svg>', b'<rect/></svg>', 'profile does not match'),
        ):
            with self.subTest(key=key, old=old):
                self.replace(self.site, key, old, new)
                self.expect_failure(error)
                self.replace(self.site, key, new, old)

    def test_wrong_grid_or_section_with_valid_sha(self):
        for i, field, change, error in ((1, 'face', lambda x: '0', 'centre mismatch'),
                                         (1, 'grade', lambda x: '1.123456789', 'grade'),
                                         (0, 'shaft_mask', lambda x: '8', 'sparse layer masks'),
                                         (0, 'section', lambda x: x.replace(':W|', ':L|'), 'sparse layer'),
                                         (0, 'section', lambda x: x+':A', 'section runs'),
                                         (0, 'ground', lambda x: 'Lava', 'ground disagrees'),
                                         (0, 'section', lambda x: x.rsplit('|', 1)[0]+'|15000', 'section top')):
            with self.subTest(field=field, error=error):
                site = self.doc['candidates'][i]
                path = self.root/site['files']['grid']
                rows = sample.read_grid(path)
                row = rows[len(rows)//2 if field in ('section', 'ground') else 0]
                changed = change(row[field])
                self.assertNotEqual(changed, row[field])
                row[field] = changed
                with path.open('w', newline='') as stream:
                    writer = csv.DictWriter(stream, fieldnames=sample.FIELDS)
                    writer.writeheader()
                    writer.writerows(rows)
                site['sha256']['grid'] = hashlib.sha256(path.read_bytes()).hexdigest()
                self.expect_failure(error)
                shutil.copyfile(self.base/site['files']['grid'], path)
                site['sha256']['grid'] = hashlib.sha256(path.read_bytes()).hexdigest()

    def test_invalid_manifest(self):
        for obj, key, new, error in (
            (self.doc, 'faces', [False], 'invalid faces'),
            (self.doc, 'seeds', self.doc['seeds']+[1234], 'invalid seeds'),
            (self.site['metrics'], 'relief', -1, 'metrics'),
            (self.site['metrics'], 'ocean_fraction', False, 'metrics'),
            (self.site['files'], 'grid', '../terrain.csv', 'path'),
            (self.site['sha256'], 'grid', 'x'*64, 'SHA-256'),
            (self.site['camera'], 'pitch', 1.2, 'camera plan'),
            (self.site['camera']['aim'], 'face', 5, 'camera plan'),
            (self.site['camera']['aim'], 'face', False, 'camera plan'),
            (self.site, 'rank', True, 'candidate'),
            (self.edge, 'id', self.site['id'], 'duplicate'),
        ):
            with self.subTest(field=key), patch.dict(obj, {key: new}):
                self.expect_failure(error)
        self.manifest.write_text('{"version":1,"version":1}')
        with self.assertRaisesRegex(ValueError, 'duplicate key'):
            verify.verify(self.root)

    def test_review_must_agree_and_contain_selected_sites(self):
        entry = dict(id=self.site['id'], seed=1234, reason='review fixture')
        path = self.root/'photographs.json'
        with patch('live.verify_review') as review:
            for photos in ([], [entry, entry], [dict(entry, seed=123)]):
                review.return_value = dict(version=1, photographs=photos)
                path.write_text(json.dumps(review.return_value))
                with self.assertRaisesRegex(ValueError, 'unmatched'):
                    verify.verify(self.root, require_live=True)
            review.return_value = dict(version=1, photographs=[entry])
            with self.assertRaisesRegex(ValueError, 'selection differs'):
                verify.verify(self.root, require_live=True)
            path.write_text(json.dumps(dict(version=1, photographs=[dict(entry, seed=1234.0)])))
            with self.assertRaisesRegex(ValueError, 'selection differs'):
                verify.verify(self.root, require_live=True)


if __name__ == '__main__':
    unittest.main()
