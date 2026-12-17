"""Integration checks for the repository developer CLI, without a display."""
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class Dev(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.env = dict(os.environ, CUBE_DEV_HOME=str(self.tmp / 'work'), WAYLAND_DISPLAY='')

    def dev(self, *args, status=0):
        result = subprocess.run([ROOT / 'dev', *args], cwd=self.tmp, env=self.env,
                                capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, status, result.stdout + result.stderr)
        self.assertNotIn('Traceback', result.stderr)
        return result.stdout + result.stderr

    def test_dsl(self):
        count = sum(1 for d in ('tests/scenes', 'docs/visual') for _ in (ROOT / d).rglob('*.dsl'))
        self.assertIn(f'{count} scenes checked', self.dev('dsl', 'check'))
        scene = self.tmp / 'bad.dsl'
        for code, expected in [('assert stream.suface_ready', 'stream.surface_ready'),
                               ('assert inventory.count.typo', 'inventory.count.typo'),
                               ('wait frames 0', '36000'), ('let a = 1\nlet a = 2', 'duplicate'),
                               ('bogus', 'command'), ('assert (', 'expression'),
                               ('teleport ${player.typo} 1 2 3 4', 'player.typo'),
                               ('status ${"}"', 'interpolation')]:
            scene.write_text(code)
            self.assertIn(expected, self.dev('dsl', 'check', scene, status=1))
        scene.write_text('let origin = [1,2,3]\nteleport ${origin.x} 1 2 3 4\nexit 0')
        self.dev('dsl', 'check', scene)
        scene.write_text('assert inventory.open && inventory.count.145 > .5 && inventory.hotbar.0 > 0')
        self.dev('dsl', 'check', scene)

    def fixture(self):
        run = self.tmp / 'sample'
        shots = run / 'screenshots'
        shots.mkdir(parents=True)
        (run / 'manifest.txt').write_text('format=voxelcraft-run\nscene=sample.dsl\nresolution=320x240\n')
        (run / 'scene.dsl').write_text('screenshot\nexit 0\n')
        (run / 'game.log').write_text('</script><script>bad()</script>')
        (shots / 'a.txt').write_text('capture.frame_id=2\nui.paused=true\n')
        (run / 'trace.jsonl').write_text(json.dumps(dict(type='sample', frame=2, stream={'pending_gen': 4}))+'\n')
        return run

    def test_view_trace(self):
        run = self.fixture()
        for args in [('scene', 'view', run), ('scene', 'diff', run, run), ('trace', run)]:
            html = Path(self.dev(*args).strip()).read_text()
            self.assertIn('capture.frame_id', html)
            self.assertNotIn('<script>bad()', html)
        (run / 'trace.jsonl').write_text('{bad')
        self.assertIn('trace.jsonl:1', self.dev('trace', run, status=2))

    def test_repro(self):
        run = self.fixture()
        (run / 'voxelcraft_save.txt').write_text('private')
        (run / 'screenshots/private.txt').symlink_to(run / 'voxelcraft_save.txt')
        archive = Path(self.dev('repro', run).strip())
        with zipfile.ZipFile(archive) as z:
            self.assertEqual(set(z.namelist()), {'scene.dsl', 'game.log', 'manifest.txt', 'trace.jsonl',
                                                 'screenshots/a.txt', 'README.txt'})
        self.dev('repro', run, '-o', archive, status=2)

    def test_coord(self):
        text = self.dev('coord', '0', '262143', '131072', '-1', '--body', '4')
        self.assertIn('chunk=16383,8192 local=15,0', text)
        self.assertIn('u+ face=5 u=0 v=131072 return=u-', text)
        self.dev('coord', '0', '262144', '0', status=2)
        self.dev('coord', '4294967296', '0', '0', status=2)

    def test_save(self):
        a, b = self.tmp / 'a', self.tmp / 'b'
        core = b'VOXELCRAFT_SAVE_V32' + struct.pack(
            '<8s4I4I9fB8sII', b'TOPOL002', 2, 2, 1, 1, 11, 0, 1234, 0,
            *([0.0] * 9), 0, b'CUBADDR2', 2, 2)
        core += struct.pack('<IIIiiiII', 0, 0, 2, 123, 456, -1, 0, 42)
        core += struct.pack('<IiiiII', 2, 11, -22, 33, 0, 0)
        a.write_bytes(core + b'tail')
        b.write_bytes(core[:-4] + struct.pack('<I', 55) + b'next')
        text = self.dev('save', 'inspect', a, '--edits')
        self.assertIn('seed=1234', text)
        self.assertIn('edit.0,0,2,123,456,-1=0,42', text)
        diff = self.dev('save', 'diff', a, b)
        self.assertIn('edit.2,11,-22,33: 0,0 -> 0,55', diff)
        self.assertIn('unparsed.sha256', diff)
        self.assertEqual(a.read_bytes(), core + b'tail')
        b.write_bytes(core[:-1])
        self.assertIn('CUBADDR2', self.dev('save', 'inspect', b, status=2))
        b.write_bytes(b'VOXELCRAFT_SAVE_V30')
        self.assertIn('unsupported', self.dev('save', 'inspect', b, status=2))

    def test_affected(self):
        text = self.dev('test', 'affected', 'src/world/surface_cube.c', '--limit', '1')
        self.assertIn('make test-one TEST=test_surface_cube', text)
        self.assertEqual(text.count('make test-one'), 1)
        self.assertIn('make test ', self.dev('test', 'affected', 'src/world/surface_cube.h'))
        docs = self.dev('test', 'affected', 'docs/development.md')
        self.assertIn('make check-docs', docs)
        self.assertNotIn('make test', docs)

    def test_survey_suggestions(self):
        paths = ('tools/survey/sample.py', 'tools/probe/terrain_preview.c', 'tests/test_survey_sample.py',
                 'tests/test_probe_tool.sh', 'tests/test_terrain_preview.py')
        output = self.dev('test', 'affected', *paths)
        self.assertEqual(output.count('./dev test survey'), 1)
        for path in paths:
            self.assertIn(path, output)
        self.assertNotIn('未匹配', output)
        self.assertNotIn('./dev test survey', self.dev('test', 'affected', 'tools/probe/README.md'))
        self.assertIn('无显示', self.dev('test', 'survey', '--help'))

    def test_batch(self):
        # Missing display fails before launch. Check retries and filtering offline.
        path = self.tmp / 'batch.json'
        self.dev('scene', 'batch', 'volcano_menu', '--retries', '1', '-o', path, status=1)
        report = json.loads(path.read_text())
        self.assertEqual(len(report['results'][0]['attempts']), 2)
        report['results'].append(dict(scene='passed', status=0))
        path.write_text(json.dumps(report))
        out = self.dev('scene', 'batch', '--failed-from', path, status=1)
        self.assertIn('volcano_menu', out)
        self.assertNotIn('passed', out)
        self.dev('scene', 'batch', 'volcano_menu', '-o', path, status=2)

    def test_artifacts(self):
        runs = self.tmp / 'work/runs'

        def create(name):
            folder = runs / f'run-{name}'
            folder.mkdir(parents=True)
            (folder / '.complete').write_text('voxelcraft-dev-v1\n')
            (folder / 'manifest.txt').write_text(f'format=voxelcraft-run\nrun_dir={folder}\nok=true\n')
            return folder

        target = self.tmp / 'private'
        target.write_text('keep')
        eligible = create('eligible')
        (eligible / 'assets').symlink_to(self.tmp)
        (eligible / 'screenshots').mkdir()
        (eligible / 'screenshots/voxelcraft_20261215_094212_000.png').write_bytes(b'png')
        (create('save') / 'voxelcraft_save.txt').write_bytes(b'save')
        (create('unknown') / 'notes').write_text('keep')
        (create('shots') / 'screenshots').symlink_to(self.tmp)
        (create('invalid') / '.complete').write_text('other')
        (create('wrong') / 'manifest.txt').write_text('format=voxelcraft-run\nrun_dir=/tmp\nok=true\n')
        (runs / 'run-link').symlink_to(self.tmp)
        (runs / 'run-unfinished').mkdir()
        before = set(runs.iterdir())
        self.assertIn('protected', self.dev('artifacts', 'list'))
        self.assertIn('dry-run', self.dev('artifacts', 'clean', '--days', '0'))
        self.dev('artifacts', 'clean', '--days', '1', '--apply')
        self.assertEqual(set(runs.iterdir()), before)
        self.dev('artifacts', 'clean', '--days', '0', '--apply')
        self.assertEqual(set(runs.iterdir()), before - {eligible})
        self.assertEqual(target.read_text(), 'keep')
        runs.rename(runs.parent / 'moved')
        runs.symlink_to(runs.parent / 'moved')
        self.dev('artifacts', 'clean', '--days', '0', '--apply', status=2)

    def test_editor(self):
        self.assertIn('stream.surface_ready\tbool', self.dev('dsl', 'fields', 'stream.surface'))
        ext = Path(self.dev('dsl', 'editor').strip())
        self.dev('dsl', 'editor', '-o', ext, status=2)
        package = json.loads((ext / 'package.json').read_text())
        for key in ('grammars', 'snippets'):
            json.loads((ext / package['contributes'][key][0]['path']).read_text())
        snippets = json.loads((ext / 'snippets.json').read_text())
        for index, snippet in enumerate(snippets.values()):
            source = re.sub(r'\$\{\d+:([^}]+)\}', r'\1', '\n'.join(snippet['body']))
            (ext / f'{index}.dsl').write_text(source)
        self.dev('dsl', 'check', ext)
        subprocess.run(['node', '--check', ext / 'extension.js'], check=True)
        subprocess.run(['node', ROOT / 'tests/dev_editor.cjs', ext], check=True)


if __name__ == '__main__':
    unittest.main()
