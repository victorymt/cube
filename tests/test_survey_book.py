"""Offline packaging tests. Mock inputs exercise the writer, never the publication gate."""
import base64
import gzip
import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import call, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools/survey'))
import book


def digest(data):
    return hashlib.sha256(data).hexdigest()


class BookTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.output = self.root/'out'/'atlas.html'
        self.files = dict(grid='terrain.csv', scene='camera.dsl', map='terrain.svg', profile='profile.svg')
        csv = ('face,u,v,du,ice_depth,ocean_depth,elevation,water_level,section\n'
               '0,1,1,-1,0,0,10,,0:R|11\n0,2,1,0,0,0,12,,0:R|5:A|8:R|13\n'
               '0,3,1,1,0,0,11,14,0:R|12:W|15\n').encode()
        self.data = dict(grid=csv, scene=b'# test only\n', report=b'test report',
                         photo=b'not an actual photo', dsl=b'# test batch\n')
        for key, kind, bottom in [('map', 'terrain', 20), ('profile', 'profile', 70)]:
            self.data[key] = (f'<svg data-kind="{kind}" data-site="one" data-grid-sha256="{digest(csv)}" '
                              f'data-transect="10 90 20 {bottom}" viewBox="0 0 100 100"/>').encode()
        self.site = dict(id='one', seed=42, rank=1, face=0, u=2, v=1, score=4, step=1, radius=1,
                         category='lake', files=self.files, metrics={}, points={},
                         sha256={k: digest(self.data[k]) for k in self.files},
                         camera=dict(face=0, u=1, v=1, altitude=2, time=.42, weather='clear',
                                     fov=50, yaw=0, pitch=0, aim={}, arc_m=2, ray_samples=1))
        self.shot = dict(id='one', seed=42, title='断层</script>', reason='甲 < 乙 & 丙',
                         renderer='test', resolution='320x240', binary_sha256='a'*64,
                         photo='photo.png', dsl='batch.dsl', report='photo.txt')
        for key, data in self.data.items():
            file = self.files[key] if key in self.files else self.shot[key]
            (self.root/file).write_bytes(data)
            if key not in self.files:
                self.shot[key+'_sha256'] = digest(data)
        self.publish([self.shot])

    def publish(self, shots, extra=()):
        manifest = dict(version=1, seeds=[42], faces=[0], candidates=[self.site, *extra])
        photos = dict(version=1, photographs=shots)
        self.proof = dict(photographs=len(shots), candidates=len(manifest['candidates']))
        for key, data in [('manifest', manifest), ('photographs', photos)]:
            text = json.dumps(data).encode()
            (self.root/(key+'.json')).write_bytes(text)
            self.proof[key+'_sha256'] = digest(text)

    def build(self):
        with patch('verify.verify', return_value=self.proof) as verify:
            book.build_book(self.root, self.output)
            verify.assert_called_once_with(self.root, require_live=True)
        return self.output.read_text(encoding='utf-8')

    def test_round_trip(self):
        text = self.build()
        self.assertEqual(text, self.build())
        self.assertTrue(text.startswith(book.SIGNATURE.decode()))
        self.assertNotIn('@@ATLAS', text)
        self.assertNotIn('断层</script>', text)
        self.assertNotIn(str(self.root), text)
        self.assertIn("default-src 'none'", text)
        self.assertNotRegex(text, r'(?i)(?:src|href)=["\'](?:https?:|//)')
        plate = json.loads(re.search(r'id="atlas">(.*)</script>', text)[1])['plates'][0]
        self.assertEqual(plate['title'], self.shot['title'])
        self.assertEqual(plate['reason'], self.shot['reason'])
        self.assertEqual(plate['rects']['map'], [.1, .9, .2, .2])
        self.assertEqual(plate['rects']['profile'], [.1, .9, .2, .7])
        self.assertEqual([c['water'] for c in plate['columns']], [None, None, 14])
        self.assertEqual(plate['columns'][1]['section'], '0:R|5:A|8:R|13')
        for key, expected in self.data.items():
            match = re.search(f'id="{key}-0" type="application/octet-stream">(.*?)</script>', text)
            raw = base64.b64decode(match[1], validate=True)
            self.assertEqual(gzip.decompress(raw) if key == 'grid' else raw, expected)

    def test_preflight_mandatory(self):
        with self.assertRaises(ValueError):
            book.build_book(self.root, self.output)
        self.assertFalse(self.output.exists())

    def test_unreviewed_site_is_only_a_location(self):
        other = dict(self.site, id='two', u=45, v=123, rank=2, note='unpublished notes', files={})
        self.publish([self.shot], [other])
        text = self.build()
        catalog = json.loads(re.search(r'id="atlas">(.*)</script>', text)[1])
        self.assertEqual([p['id'] for p in catalog['plates']], ['one'])
        self.assertEqual(catalog['stations'][1], dict(id='two', seed=42, u=45, v=123, face=0))
        self.assertEqual(catalog['face_size'], book.FACE_SIZE)
        self.assertEqual(catalog['layers']['W'], list(book.LAYER['W']))
        self.assertNotIn('unpublished notes', text)

    def test_replaced_assets_keep_prior_book(self):
        text = self.build()
        for name in (*self.files.values(), 'photo.png', 'batch.dsl', 'photo.txt',
                     'manifest.json', 'photographs.json'):
            with self.subTest(file=name):
                path = self.root/name
                original = path.read_bytes()
                path.write_bytes(original+b' ')
                with self.assertRaisesRegex(ValueError, 'changed after verification'):
                    self.build()
                self.assertEqual(text, self.output.read_text(encoding='utf-8'))
                path.write_bytes(original)

    def test_invalid_selection(self):
        for selection in ([], [self.shot]*2, [dict(self.shot, seed=99)], [dict(self.shot, id='unknown')]):
            self.publish(selection)
            with self.assertRaises(ValueError):
                self.build()
        self.assertFalse(self.output.exists())

    def test_mislabeled_section(self):
        data = self.data['map'].replace(b'data-site="one"', b'data-site="two"')
        (self.root/self.files['map']).write_bytes(data)
        self.site['sha256']['map'] = digest(data)
        self.publish([self.shot])
        with self.assertRaisesRegex(ValueError, 'inconsistent terrain transect'):
            self.build()

    def test_unrelated_outputs_are_untouched(self):
        existing = self.root/'existing.html'
        existing.write_bytes(b'user file')
        link = self.root/'link.html'
        link.symlink_to(existing)
        source = self.root/'template.html'
        source.write_bytes(book.TEMPLATE.read_bytes())
        for path in (existing, link, book.TEMPLATE, source, self.root/'manifest.json'):
            with self.assertRaises(ValueError):
                book.build_book(self.root, path)
        self.assertEqual(existing.read_bytes(), b'user file')
        self.assertEqual(source.read_bytes(), book.TEMPLATE.read_bytes())

    def second_batch(self):
        other = BookTest()
        other.setUp()
        self.addCleanup(other.doCleanups)
        other.site.update(id='two', u=7)
        other.shot.update(id='two', title='第二站')
        for key in ('map', 'profile'):
            svg = other.data[key].replace(b'data-site="one"', b'data-site="two"')
            (other.root/other.files[key]).write_bytes(svg)
            other.site['sha256'][key] = digest(svg)
        other.publish([other.shot])
        return other

    def test_merged_sources_preserve_selection_and_seed_identity(self):
        other = self.second_batch()
        with patch('verify.verify', side_effect=[self.proof, other.proof]) as verify:
            book.build_book(self.root, self.output, include=(other.root,))
            self.assertEqual(verify.call_args_list, [call(self.root, require_live=True),
                                                     call(other.root, require_live=True)])
        text = self.output.read_text(encoding='utf-8')
        catalog = json.loads(re.search(r'id="atlas">(.*)</script>', text)[1])
        self.assertEqual(catalog['sources'], [self.proof, other.proof])
        self.assertEqual(catalog['seeds'], [42])
        self.assertEqual(catalog['faces'], [0])
        self.assertEqual([s['id'] for s in catalog['stations']], ['one', 'two'])
        self.assertEqual([(p['id'], p['batch']) for p in catalog['plates']], [('one', 0), ('two', 1)])
        self.assertIn('id="photo-1"', text)
        self.assertNotIn(str(other.root), text)

    def test_failed_merge_never_replaces_published_book(self):
        text = self.build()
        other = self.second_batch()
        with self.assertRaisesRegex(ValueError, 'duplicate survey directory'):
            book.build_book(self.root, self.output, include=(self.root,))
        with self.assertRaisesRegex(ValueError, 'read-only'):
            book.build_book(self.root, other.output, include=(other.root,))
        with patch('verify.verify', side_effect=[self.proof, ValueError('pending review')]):
            with self.assertRaisesRegex(ValueError, 'pending review'):
                book.build_book(self.root, self.output, include=(other.root,))
        (other.root/'photo.png').write_bytes(b'changed')
        with patch('verify.verify', side_effect=[self.proof, other.proof]):
            with self.assertRaisesRegex(ValueError, 'changed after verification'):
                book.build_book(self.root, self.output, include=(other.root,))
        other.publish([other.shot], [self.site])
        other.proof['candidates'] = 2
        with patch('verify.verify', side_effect=[self.proof, other.proof]):
            with self.assertRaisesRegex(ValueError, 'duplicate survey station: one'):
                book.build_book(self.root, self.output, include=(other.root,))
        self.assertEqual(self.output.read_text(encoding='utf-8'), text)


if __name__ == '__main__':
    unittest.main()
