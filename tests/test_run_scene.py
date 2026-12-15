"""Exercise the scene runner without a game binary or desktop session."""
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
RUNNER = REPO / 'scripts/run-scene.sh'


class SceneRunner(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.run_dir = self.root / 'artifacts'
        self.binary = self.root / 'fake-game'
        self.binary.write_text('#!/bin/sh\necho "GAME_WINDOW mode=hidden backend=wayland '
                               'framebuffer=640x480 renderer=llvmpipe (LLVM 19, 256 bits)"\n')
        self.binary.chmod(0o700)

    def replay(self, text, *options, expected=0):
        scene = self.root / 'source.dsl'
        scene.write_bytes(text.encode())
        # Only the runner checks for a socket. The fake binary never connects.
        display, peer = socket.socketpair()
        with display, peer:
            result = subprocess.run([RUNNER, '--binary', self.binary, '--scene-file', scene,
                                     '--run-dir', self.run_dir, *options], cwd=self.root,
                                    env=dict(os.environ, WAYLAND_DISPLAY='/proc/self/fd/0',
                                             XDG_RUNTIME_DIR=str(self.root)),
                                    stdin=display, capture_output=True, text=True)
        self.assertEqual(result.returncode, expected, result.stderr)
        self.assertEqual(scene.read_bytes(), text.encode())
        return result

    def test_list_offline(self):
        result = subprocess.run([RUNNER, '--list', 'volcano'], cwd=self.root,
                                env=dict(os.environ, WAYLAND_DISPLAY=''), capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), sorted(
            path.stem for path in (REPO / 'tests/scenes').glob('*volcano*.dsl')))

    def test_append_before_explicit_exit(self):
        self.replay('start\r\n  exit 7;\r\n# end', '--append-dsl', 'pause on\nassert true')
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(),
                         ['start', 'pause on', 'assert true', '  exit 7;', '# end'])

    def test_append_without_final_newline(self):
        self.replay('# exit 0\nstart', '--append-dsl', 'exit;')
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(),
                         ['# exit 0', 'start', 'exit;'])

    def test_conflicting_exits(self):
        result = self.replay('exit 7', '--append-dsl', 'exit 0', expected=2)
        self.assertIn('exit', result.stderr)
        self.assertFalse((self.run_dir / 'game.log').exists())

    def test_interactive(self):
        self.replay('start', '--interactive', '--append-dsl', 'input manual')
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(), ['start', 'input manual'])

    def test_manifest_and_missing_capture(self):
        result = self.replay('screenshot;', expected=1)
        self.assertIn('produced no capture', result.stderr)
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(), ['screenshot;', 'exit 0'])
        fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
        self.assertTrue({'backend=wayland', 'framebuffer=640x480', 'renderer=llvmpipe (LLVM 19, 256 bits)',
                         'render_environment=software', 'ok=false', 'expects_capture=1'} <= set(fields))


if __name__ == '__main__':
    unittest.main()
