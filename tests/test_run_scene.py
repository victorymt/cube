"""Exercise the scene runner without a game binary or desktop session."""
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import unittest
from zipfile import ZipFile

REPO = Path(__file__).resolve().parents[1]
RUNNER = REPO / 'scripts/run-scene.sh'
FAKE_TRACE = r'''
for arg do
    if [ "$arg" = --debug-trace ]; then
        echo "DEBUG_TRACE path=$PWD/trace.jsonl"
        printf '{"version":1,"type":"start","path":"%s"}\n' "$PWD/trace.jsonl" >trace.jsonl
        echo '{"version":1,"type":"stop","frame":0}' >>trace.jsonl
    fi
done
'''


class SceneRunner(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.run_dir = self.root / 'artifacts'
        self.binary = self.root / 'fake-game'
        self.binary.write_text('#!/bin/sh\nprintf "%s\\n" "$@" > arguments\n'
                               'echo "GAME_WINDOW mode=hidden backend=wayland '
                               'framebuffer=640x480 renderer=llvmpipe (LLVM 19, 256 bits)"\n' + FAKE_TRACE)
        self.binary.chmod(0o700)
        self.env = dict(os.environ, CUBE_DEV_HOME=str(self.root / 'dev'), PYTHONDONTWRITEBYTECODE='1')
        for name in ('WAYLAND_DISPLAY', 'XDG_RUNTIME_DIR', 'DISPLAY', 'CUBE_GPU_LEASE',
                     'CUBE_CPU_LEASE', 'CUBE_CPU_WORKERS', 'CUBE_CPU_FD'):
            self.env.pop(name, None)

    def replay(self, text, *options, expected=0, desktop=True, **environment):
        scene = self.root / 'source.dsl'
        scene.write_bytes(text.encode())
        env = self.env.copy()
        if desktop:
            env.update(WAYLAND_DISPLAY='/proc/self/fd/0', XDG_RUNTIME_DIR=str(self.root))
        env.update(environment)
        # Only the runner checks for a socket. The fake binary never connects.
        display, peer = socket.socketpair()
        with display, peer:
            result = subprocess.run([RUNNER, '--binary', self.binary, '--scene-file', scene,
                                     '--run-dir', self.run_dir, *options], cwd=self.root,
                                    env=env, stdin=display, capture_output=True, text=True)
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
        self.replay('start', '--interactive', '--append-dsl', 'input manual', '--chunk-workers', 'auto')
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(), ['start', 'input manual'])
        self.assertEqual((self.run_dir / 'arguments').read_text().splitlines()[:5], [
            '--debug-visible', '--debug-resolution', '1280x720', '--chunk-workers', 'auto'])

    def test_graphical_defaults(self):
        self.replay('start', CUBE_GPU_LEASE='exclusive')
        self.assertEqual((self.run_dir / 'arguments').read_text().splitlines(), [
            '--debug-hidden', '--debug-resolution', '1280x720', '--debug-script',
            str(self.run_dir / 'scene.dsl'), '--debug-trace', str(self.run_dir / 'trace.jsonl')])

    def test_manifest_and_missing_capture(self):
        result = self.replay('screenshot;', expected=1)
        self.assertIn('produced no capture', result.stderr)
        self.assertEqual((self.run_dir / 'scene.dsl').read_text().splitlines(), ['screenshot;', 'exit 0'])
        fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
        self.assertTrue({'backend=wayland', 'framebuffer=640x480', 'renderer=llvmpipe (LLVM 19, 256 bits)',
                         'render_environment=software', 'ok=false', 'expects_capture=1'} <= set(fields))

    def simulate_binary(self, tail='echo "DEBUG_SCRIPT exit code=0"'):
        self.binary.write_text('''#!/bin/sh
set -eu
printf '%s\\n' "$@" > arguments
echo "GAME_WINDOW mode=simulate backend=none framebuffer=0x0 renderer=none"
''' + FAKE_TRACE + tail + '\necho "GAME_SIMULATE stopped frames=3 ticks=1"\n')

    def test_incomplete_trace_fails_even_with_successful_exit(self):
        for index, fault in enumerate((
                'rm trace.jsonl',
                'sed -i 1d trace.jsonl',
                'sed -i 2d trace.jsonl',
                'truncate -s -1 trace.jsonl',
                'truncate -s -5 trace.jsonl',
                'echo "Debug trace write failed for trace.jsonl: File too large"',
                'echo "Debug trace close failed for trace.jsonl: Input/output error"',
                'echo "Failed to open debug trace trace.jsonl: Permission denied"')):
            with self.subTest(fault=fault):
                self.run_dir = self.root / str(index)
                self.simulate_binary(fault + '\necho "DEBUG_SCRIPT exit code=0"')
                self.replay('exit 0', '--simulate', desktop=False, expected=1)
                fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
                self.assertTrue({'status=0', 'ok=false'} <= set(fields))
                self.assertTrue(any(line.startswith('failure=debug trace') for line in fields))

    def test_graphical_trace_requires_start_receipt(self):
        self.binary.write_text(self.binary.read_text().replace('DEBUG_TRACE path=', 'IGNORED path='))
        result = self.replay('exit 0', expected=1)
        self.assertIn('debug trace missing or incomplete', result.stderr)

    def test_force_rejects_stale_trace(self):
        self.replay('exit 0')
        os.utime(self.run_dir / 'trace.jsonl', (1, 1))
        self.binary.write_text(self.binary.read_text().replace(FAKE_TRACE,
                               '\necho "DEBUG_TRACE path=$PWD/trace.jsonl"\n'))
        result = self.replay('exit 0', '--force', expected=1)
        self.assertIn('debug trace missing or incomplete', result.stderr)

    def test_exit_124_requires_shutdown_receipt(self):
        for stopped, reason in ((False, 'timeout after 5s'), (True, 'game exited with status 124')):
            with self.subTest(stopped=stopped):
                self.run_dir = self.root / str(stopped)
                tail = 'echo "DEBUG_SCRIPT exit code=124"\n'
                if stopped:
                    tail += 'echo "DEBUG_CONTROL stopped"\n'
                self.simulate_binary(tail + 'exit 124')
                self.replay('exit 124', '--simulate', '--timeout', '5', desktop=False, expected=1)
                fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
                self.assertTrue({'status=124', 'ok=false', 'failure=' + reason} <= set(fields))

    def test_simulate_without_display(self):
        self.simulate_binary()
        self.run_dir = self.root / 'no display'
        result = self.replay('start', '--simulate', '--trace-frames', '--append-dsl', 'wait frames 2',
                             desktop=False)
        self.assertEqual(result.stderr, '')
        self.assertEqual((self.run_dir / 'arguments').read_text().splitlines(), [
            '--debug-simulate', '--debug-script', str(self.run_dir / 'scene.dsl'),
            '--debug-trace', str(self.run_dir / 'trace.jsonl'), '--debug-trace-frames'])
        self.assertEqual((self.run_dir / 'scene.dsl').read_text(), 'start\nwait frames 2\nexit 0\n')
        self.assertEqual((self.run_dir / 'assets').resolve(), (REPO / 'assets').resolve())
        fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
        self.assertTrue({'window_mode=simulate', 'resolution=none', 'backend=none', 'framebuffer=0x0',
                         'renderer=none', 'render_environment=none', 'ok=true', 'capture_count=0',
                         'trace_frames=1'} <= set(fields))

    def test_cpu_queue_workers(self):
        self.simulate_binary()
        self.replay('start', '--debug-simulate', '--no-trace', desktop=False,
                    CUBE_CPU_LEASE='simulate', CUBE_CPU_WORKERS='2')
        args = (self.run_dir / 'arguments').read_text().splitlines()
        self.assertEqual(args[args.index('--chunk-workers') + 1], '2')
        self.assertNotIn('--debug-trace', args)
        self.assertIn('chunk_workers=2', (self.run_dir / 'manifest.txt').read_text().splitlines())

    def test_simulate_conflicts_stop_before_launch(self):
        for options, env, reason in [
                (['--simulate', '--interactive'], {}, '--interactive'),
                (['--resolution', '640x480', '--simulate'], {}, '--resolution'),
                (['--simulate', '--debug-simulate'], {}, '--simulate'),
                (['--simulate'], {'CUBE_GPU_LEASE': 'exclusive'}, 'GPU'),
                (['--simulate'], {'CUBE_CPU_LEASE': 'survey'}, '--profile simulate'),
                ([], {'CUBE_CPU_LEASE': 'simulate'}, '--simulate'),
                (['--simulate'], {'CUBE_CPU_LEASE': 'simulate'}, 'CUBE_CPU_WORKERS'),
                (['--simulate'], {'CUBE_CPU_LEASE': 'simulate', 'CUBE_CPU_WORKERS': 'auto'}, 'CUBE_CPU_WORKERS'),
                (['--simulate', '--chunk-workers', '2'],
                 {'CUBE_CPU_LEASE': 'simulate', 'CUBE_CPU_WORKERS': '1'}, '--chunk-workers'),
                (['--simulate', '--chunk-workers', 'auto'],
                 {'CUBE_CPU_LEASE': 'simulate', 'CUBE_CPU_WORKERS': '2'}, '--chunk-workers'),
                (['--chunk-workers', '9'], {}, '--chunk-workers'),
                ([], {}, 'WAYLAND_DISPLAY')]:
            with self.subTest(options=options, env=env):
                result = self.replay('start', *options, expected=2, desktop=False, **env)
                self.assertIn(reason, result.stderr)
                self.assertFalse(self.run_dir.exists())

    def test_simulate_preserves_engine_failures(self):
        self.simulate_binary('echo "DEBUG_SCRIPT error code=callback message=unsupported"; exit 3')
        result = self.replay('screenshot', '--simulate', desktop=False, expected=1)
        self.assertIn('message=unsupported', result.stderr)
        fields = (self.run_dir / 'manifest.txt').read_text().splitlines()
        self.assertTrue({'ok=false', 'status=3', 'expects_capture=1', 'capture_count=0'} <= set(fields))

    def test_simulate_requires_actual_simulation_and_completion(self):
        for index, tail in enumerate((None, 'true', 'exit 0', 'echo "DEBUG_SCRIPT exit code=0"; exit 0')):
            with self.subTest(tail=tail):
                self.run_dir = self.root / str(index)
                if tail is not None:
                    self.simulate_binary(tail)
                self.replay('start', '--simulate', desktop=False, expected=1)
                self.assertIn('ok=false', (self.run_dir / 'manifest.txt').read_text().splitlines())

    def test_simulate_does_not_accept_skipped_screenshot(self):
        self.simulate_binary()
        result = self.replay('screenshot', '--simulate', desktop=False, expected=1)
        self.assertIn('cannot capture screenshots', result.stderr)

    def test_simulate_batch_and_repro(self):
        def dev(*args, pass_fds=(), expected=0):
            result = subprocess.run([REPO / 'dev', *args], cwd=self.root, env=self.env, pass_fds=pass_fds,
                                    capture_output=True, text=True, timeout=20)
            self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
            return result

        # The inherited CPU ticket must reach the game, even through batch and timeout.
        self.simulate_binary('test "/proc/self/fd/$CUBE_CPU_FD" -ef "$TEST_TICKET"\n'
                             'echo "DEBUG_SCRIPT exit code=0"')
        scene = self.root / 'input.dsl'
        scene.write_text('start\n')
        with (self.root / 'ticket').open('w') as f:
            self.env.update(CUBE_CPU_LEASE='simulate', CUBE_CPU_WORKERS='2', CUBE_CPU_FD=str(f.fileno()),
                            TEST_TICKET=f.name)
            dev('scene', 'batch', '--simulate', '--chunk-workers', '1', '--no-trace', '--binary', self.binary,
                '-o', 'batch.json', scene, pass_fds=(f.fileno(),))
        batch = json.loads((self.root / 'batch.json').read_text())
        self.assertTrue(batch['options']['simulate'])
        self.assertEqual(batch['options']['chunk_workers'], '1')
        run = Path(batch['results'][0]['attempts'][0]['run'])
        self.assertTrue((run / '.complete').is_file())
        self.assertEqual((run / 'arguments').read_text().splitlines()[:3], [
            '--debug-simulate', '--chunk-workers', '1'])
        # A reused directory may contain visual artifacts from a previous run.
        (run / 'screenshots').mkdir()
        (run / 'screenshots/old.png').write_bytes(b'old')
        (run / 'scene-perf.keyvalue').touch()
        (run / 'trace.jsonl').touch()
        dev('scene', 'view', '-o', 'view.html')
        html = (self.root / 'view.html').read_text()
        self.assertIn('GAME_SIMULATE stopped', html)
        self.assertNotIn('"name": "old"', html)
        self.assertIn('tracing disabled', dev('trace', expected=2).stderr)
        dev('repro', '-o', 'case.zip')
        with ZipFile(self.root / 'case.zip') as z:
            self.assertEqual(set(z.namelist()), {'manifest.txt', 'scene.dsl', 'game.log', 'README.txt'})
            self.assertIn(b'./dev scene run --simulate', z.read('README.txt'))
            self.assertNotIn(b'--resolution', z.read('README.txt'))


if __name__ == '__main__':
    unittest.main()
