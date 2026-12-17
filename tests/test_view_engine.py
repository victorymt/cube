"""Exercise the real stdin pipes and terminal replies without a display."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit.view_engine import Engine, ShaderRejected


GAME = r'''
import os, sys
from pathlib import Path
assert sys.argv[1:] == ['--debug-resolution', '1280x720', '--debug-script', 'start.dsl',
                        '--debug-stdin', '--debug-on-demand']
assert Path('assets').is_dir()
Path('pid').write_text(str(os.getpid()))
startup = Path('start.dsl').read_text().strip()
if startup == 'bad':
    print('DEBUG_SCRIPT error source=start.dsl line=1', flush=True)
    sys.exit(3)
print('DEBUG_CONTROL ready')
print('DEBUG_SCRIPT loaded path=start.dsl batch=0')
print('DEBUG_SCRIPT complete source=start.dsl', flush=True)
Path('screenshots').mkdir()
done = 'DEBUG_SCRIPT complete source=stdin'
active, revision = 'builtin', 0
for index, line in enumerate(sys.stdin):
    assert line == 'repeat 1 {\n'
    action = next(sys.stdin).strip()
    if action.startswith('render shader '):
        assert next(sys.stdin) == '}\n'
        op = action.split()[-1]
        fault = Path('fault').read_text() if Path('fault').exists() else ''
        if fault in ('reject', 'changed', 'no-terminal', 'bad-terminal'):
            print(f'DEBUG_CONTROL render shader error action={op} active={active} '
                  f'revision={revision + (fault == "changed")} reason=shader_compile', flush=True)
            if fault == 'no-terminal': continue
            reason = 'wrong' if fault == 'bad-terminal' else 'shader_compile'
            print('DEBUG_SCRIPT error source=stdin line=2 column=1 code=callback '
                  f'message=debug command failed: {reason}', flush=True)
        else:
            if op == 'reload': active, revision = 'preview', revision + 1
            if op == 'builtin': active = 'builtin'
            if fault == 'wrong-action': op = 'export'
            if fault == 'wrong-mode': active = 'builtin'
            if fault == 'reversed': print(done)
            print(f'DEBUG_CONTROL render shader ok action={op} active={active} revision={revision}')
            print(done, flush=True)
        continue
    assert next(sys.stdin) == 'screenshot\n' and next(sys.stdin) == '}\n'
    if action == 'break': sys.exit(4)
    if action == 'wait': sys.stdin.read(); break
    if action == 'error': print('DEBUG_SCRIPT error source=stdin line=2', flush=True)
    if action == 'menu': print('DEBUG_CONTROL screenshot error reason=not_playing', flush=True)
    if action == 'partial': print('DEBUG_CONTROL capture partial png=x', flush=True)
    p = Path('screenshots') / str(0 if action == 'reuse' else index)
    if index % 2 and action != 'no-terminal': print(done, flush=True)
    if action == 'no-image': continue
    if action != 'reuse':
        data = b'\x89PNG\r\n\x1a\n' + action.encode()
        if action != 'truncated': data += b'\0\0\0\0IEND\xaeB`\x82'
        p.with_suffix('.png').write_bytes(data)
        if action != 'missing': p.with_suffix('.txt').write_text(action)
    report = 'screenshots/other' if action == 'mismatch' else str(p)
    print(f'DEBUG_CONTROL capture ok png={p}.png report={report}.txt', flush=True)
    if not index % 2 and action != 'no-terminal': print(done, flush=True)
'''


class ViewEngineTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        (self.root / 'assets').mkdir()
        self.binary = self.root / 'game'
        self.binary.write_text(f'#!{sys.executable}\n' + GAME)
        self.binary.chmod(0o700)

    def start(self, startup='start'):
        self.run_dir = Path(tempfile.mkdtemp(dir=self.root))
        engine = Engine(self.binary, self.root, self.run_dir, '1280x720', startup, 5)
        self.addCleanup(engine.close)
        return engine

    def test_either_reply_order_and_replay(self):
        game = self.start()
        for invalid in ('', 'exit 0\nscreenshot', 'screenshot\nscreenshot',
                        'x' * 2048 + '\nscreenshot', '}\nscreenshot'):
            with self.assertRaises(RuntimeError):
                game.capture(invalid)
        replay = 'start\n'
        for action in ('first', 'second', 'third'):
            png, report = game.capture(action + '\nscreenshot\n')
            self.assertEqual(png.read_bytes()[8:-12], action.encode())
            self.assertEqual(report.read_text(), action)
            self.assertEqual(png.with_suffix('.txt'), report)
            replay += f'repeat 1 {{\n{action}\nscreenshot\n}}\n'
        self.assertTrue(game.alive)
        game.close()
        game.close()
        self.assertFalse(game.alive)
        self.assertEqual((self.run_dir / 'replay.dsl').read_text(), replay)
        self.assertEqual((self.run_dir / 'game.log').read_text().count('capture ok'), 3)

    def test_errors_never_supply_the_next_frame(self):
        with self.assertRaisesRegex(RuntimeError, 'error source=start.dsl'):
            self.start('bad')
        self.assertFalse((Path('/proc') / (self.run_dir / 'pid').read_text()).exists())
        for action in ('reuse', 'missing', 'mismatch', 'truncated', 'partial', 'break',
                       'error', 'menu', 'wait', 'no-image', 'no-terminal'):
            with self.subTest(action=action):
                game = self.start()
                game.capture('first\nscreenshot')
                if action in {'wait', 'no-image', 'no-terminal'}:
                    game.timeout = 0.1
                with self.assertRaises(RuntimeError):
                    game.capture(action + '\nscreenshot')
                self.assertFalse(game.alive)
                with self.assertRaises(RuntimeError):
                    game.capture('another\nscreenshot')

    def test_close_while_waiting(self):
        game = self.start()
        with ThreadPoolExecutor(1) as pool:
            pending = pool.submit(game.capture, 'wait\nscreenshot')
            game.close()
            with self.assertRaises(RuntimeError):
                pending.result(timeout=3)
        self.assertFalse(Path(f'/proc/{game.pid}').exists())

    def test_rejected_reload_keeps_program_and_next_frame(self):
        game = self.start()
        with self.assertRaises(ValueError):
            game.shader('reload\nexit 0')
        self.assertEqual(game.shader('export'), dict(active='builtin', revision=0))
        fault = self.run_dir / 'fault'
        for revision in (1, 2):
            fault.write_text('reject')
            with self.assertRaisesRegex(ShaderRejected, 'shader_compile'):
                game.shader('reload')
            self.assertTrue(game.alive)
            fault.write_text('')
            self.assertEqual(game.shader('reload'), dict(active='preview', revision=revision))
            self.assertEqual(game.capture('ready\nscreenshot')[1].read_text(), 'ready')
        for _ in range(2):
            self.assertEqual(game.shader('builtin'), dict(active='builtin', revision=2))
        self.assertEqual((self.run_dir / 'replay.dsl').read_text().count('render shader reload'), 4)

    def test_incomplete_or_wrong_shader_ack_closes_session(self):
        for fault in ('changed', 'no-terminal', 'bad-terminal', 'wrong-action', 'wrong-mode', 'reversed'):
            with self.subTest(fault=fault):
                game = self.start()
                (self.run_dir / 'fault').write_text(fault)
                game.timeout = .2
                with self.assertRaises(RuntimeError) as error:
                    game.shader('reload')
                self.assertNotIsInstance(error.exception, ShaderRejected)
                self.assertFalse(game.alive)


if __name__ == '__main__':
    unittest.main()
