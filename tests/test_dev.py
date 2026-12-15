"""Integration checks for the repository developer CLI, without a display."""
import json
import os
from pathlib import Path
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
        self.assertIn('75', self.dev('dsl', 'check'))
        scene = self.tmp / 'bad.dsl'
        for code, expected in [('assert stream.suface_ready', 'stream.surface_ready'),
                               ('wait frames 0', '36000'), ('let a = 1\nlet a = 2', 'duplicate'),
                               ('bogus', 'command'), ('assert (', 'expression'),
                               ('teleport ${player.typo} 1 2 3 4', 'player.typo'),
                               ('status ${"}"', 'interpolation')]:
            scene.write_text(code)
            self.assertIn(expected, self.dev('dsl', 'check', scene, status=1))
        scene.write_text('let origin = [1,2,3]\nteleport ${origin.x} 1 2 3 4\nexit 0')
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


if __name__ == '__main__':
    unittest.main()
