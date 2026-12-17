"""Exercise the local panel server, client isolation and GPU lease without a game."""
from concurrent.futures import ThreadPoolExecutor
import fcntl
import json
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import cli, debug_view as view


class DebugView(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.lock = self.root / 'gpu'
        self.pid, self.alive, self.calls = 101, True, []
        self.idle_png = False
        self.session = view.Session(self.root, self, 10, '1280x720', self.lock)
        self.server = view.ThreadingHTTPServer(('127.0.0.1', 0), view.Handler)
        self.server.view, self.server.prefix = self.session, '/private/'
        self.thread = threading.Thread(target=self.server.serve_forever, args=(0.02,))
        self.thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.thread.join)
        self.addCleanup(self.server.shutdown)

    def capture(self, script, *, on_cpu=None):
        with self.lock.open('a') as handle, self.assertRaises(BlockingIOError):
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        self.calls.append(script)
        if on_cpu:
            on_cpu()
            with self.lock.open('a') as handle:
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        image, report = [self.root / f'frame{len(self.calls)}.{ext}' for ext in ('png', 'txt')]
        image.write_bytes(str(len(self.calls)).encode())
        report.write_text(f'capture.frame_id={len(self.calls)}\ncapture.simulation_tick=42\n'
                          'capture.world_generation=1\ncamera.position=1,2,3\ncamera.target=4,5,6\n'
                          'camera.fov_y_degrees=50\n')
        return image, report

    def close(self):
        self.alive = False

    def fetch(self, path, body=None, status=200, **headers):
        with view.closing(view.HTTPConnection('127.0.0.1', self.server.server_port, timeout=5)) as http:
            http.request('GET' if body is None else 'POST', path, body,
                         {'Content-Type': 'application/json', **headers})
            reply = http.getresponse()
            data = reply.read()
            self.assertEqual(reply.status, status, data)
            return json.loads(data) if reply.getheader('Content-Type') == 'application/json' else data

    def test_local_panel(self):
        self.assertIn(b'<html', self.fetch('/private/'))
        for path in ('/api/status', '/private/../game.log', '/private/session.json',
                     '/private/shots/%2e%2e/assets/a.png', '/private/shots/1.txt'):
            self.fetch(path, status=404)
        self.fetch('/private/api/status', status=404, Host='localhost')
        self.fetch('/private/api/capture', '{}', status=404, Origin='null')
        for body in ('{', '{"scene":"ring","dsl":"exit 0"}', ' ' * 1025, '{"scene":"ring","fov":900}'):
            self.fetch('/private/api/capture', body, status=400)
        status = self.fetch('/private/api/status')
        for scene, close in {'ring': 'hall', 'canyon': 'cliff'}.items():
            self.assertEqual(status['nearby'][scene], close)
            self.assertNotIn('normal', status['supported'][scene])
            self.assertIn('normal', status['supported'][close])
            body = json.dumps({'scene': scene, 'mode': 'normal'})
            self.assertIn(close, self.fetch('/private/api/capture', body, status=400)['error'])
        self.assertEqual(self.calls, [])
        self.assertFalse(self.lock.exists())
        self.assertEqual(self.fetch('/private/api/status')['history'], [])
        self.assertEqual(status['batch_stats'], dict(completed=0, failed=0, shots=0))
        self.assertIsNone(status['last_batch'])
        self.assertFalse((self.root / 'batches.jsonl').exists())

    @patch.object(view.scenes, 'verify')
    def test_shader_reload_is_private_and_recoverable(self, verify):
        def submit(**values):
            return self.fetch('/private/api/capture', json.dumps({'scene': 'ring', **values}))

        def shader(action):
            with self.lock.open('a') as handle, self.assertRaises(BlockingIOError):
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            actions.append((action, len(self.calls)))
            if len(actions) == 2:
                raise view.ShaderRejected('shader_compile')
            return dict(active='preview' if action == 'reload' else 'builtin', revision=1)

        reload = '{"scene":"canyon","shader":"reload"}'
        self.fetch('/private/api/capture', reload, status=400)
        self.assertFalse(self.fetch('/private/api/status')['shader_preview'])
        self.session.info['shader_preview'] = True
        actions, self.shader = [], shader
        for key, value in [('shader', 'export'), ('shader', 'reload\nexit 0'), ('shader', None),
                           ('source', 'void main(){}'), ('path', 'world.frag')]:
            self.fetch('/private/api/capture', json.dumps({'scene': 'ring', key: value}), status=400)
        for name in ('world.frag', 'water.frag'):
            (self.root / name).write_text('local only')
            self.fetch('/private/' + name, status=404)
        first = submit(shader='reload')
        self.assertEqual(first['shader'], dict(active='preview', revision=1))
        self.assertEqual(self.fetch('/private/api/capture', reload, status=422), {'error': 'shader_compile'})
        status = self.fetch('/private/api/status')
        self.assertTrue(status['alive'] and status['shader_preview'])
        self.assertFalse(status['busy'])
        self.assertEqual(status['history'], [first])
        second = submit()
        self.assertEqual(second['settings']['shader'], 'builtin')
        self.assertEqual(second['shader'], dict(active='builtin', revision=1))
        self.assertEqual(actions, [('reload', 0), ('reload', 1), ('builtin', 1)])
        self.assertNotIn('photo on', self.calls[-1])
        self.assertEqual(verify.call_count, 2)

    @patch.object(view.scenes, 'verify')
    def test_compare_blocks_competing_scene_until_b(self, verify):
        started, resume = threading.Event(), threading.Event()
        original = self.capture

        self.session.info['idle_png'] = True

        def pause(script, *, on_cpu=None):
            if not self.calls:
                self.assertIsNone(on_cpu)
                return original(script)
            self.assertIsNotNone(on_cpu)

            def release():
                on_cpu()
                if len(self.calls) == 2:
                    started.set()
                    if not resume.wait(3):
                        raise RuntimeError('missing second client')
            return original(script, on_cpu=release)

        body = json.dumps(dict(scene='ring', mode='clay', light=.5, fog=1, exposure=-1, fov=50))
        with (patch.object(self, 'capture', pause), patch.object(view, 'gpu', wraps=view.gpu) as lease,
              ThreadPoolExecutor(2) as pool):
            pair = pool.submit(self.fetch, '/private/api/compare', body)
            try:
                self.assertTrue(started.wait(2))
                single = pool.submit(self.fetch, '/private/api/capture', '{"scene":"forest"}')
                for _ in range(100):
                    state = self.fetch('/private/api/status')
                    if state['queued'] == 1:
                        self.assertEqual(state['history'], [])
                        self.assertEqual(len(self.calls), 2)
                        with self.lock.open('a') as handle:
                            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
                        break
                    time.sleep(.01)
                else:
                    self.fail('other client did not queue')
            finally:
                resume.set()
            result, forest = pair.result(), single.result()
            self.assertEqual(lease.call_count, 2)
        a, b = result['a'], result['b']
        self.assertEqual(a['settings'], dict(scene='ring', mode='final', light=1, fog=0, exposure=0, fov=50))
        self.assertEqual(b['settings'], json.loads(body))
        self.assertEqual(b['baseline_id'], a['id'])
        self.assertEqual([a['id'], b['id'], forest['id']], [1, 2, 3])
        self.assertEqual(self.fetch('/private/api/status')['history'], [a, b, forest])
        self.assertNotIn('photo on', self.calls[1])
        self.assertIn('render debug clay', self.calls[1])
        self.assertEqual(verify.call_count, 3)
        batches = [json.loads(line) for line in (self.root / 'batches.jsonl').read_text().splitlines()]
        self.assertEqual([b['released_on_cpu'] for b in batches], [True, True])
        self.assertEqual(self.fetch('/private/api/status')['last_batch'], batches[-1])

    @patch.object(view.scenes, 'verify')
    def test_compare_rejects_invalid_b_before_a_and_keeps_a_on_reload_failure(self, verify):
        path, reload = '/private/api/compare', '{"scene":"hall","shader":"reload"}'
        for body in (reload, '[{"scene":"ring"}]', '{"scene":"ring","mode":"normal"}'):
            self.fetch(path, body, status=400)
        self.assertFalse(self.lock.exists())
        self.assertEqual(self.calls, [])
        self.session.info['shader_preview'] = True
        actions = []

        def shader(action):
            actions.append(action)
            if len(actions) == 2:
                raise view.ShaderRejected('shader_compile')
            return dict(active=action)

        self.shader = shader
        error = self.fetch(path, reload, status=422)
        self.assertNotIn('b', error)
        self.assertIn('#1', error['error'])
        self.assertEqual(error['a']['settings']['shader'], 'builtin')
        self.assertEqual(self.fetch('/private/api/status')['history'], [error['a']])
        self.assertEqual(self.fetch('/private/shots/1.png'), b'1')
        self.fetch('/private/shots/2.png', status=404)
        self.assertTrue(self.alive)
        success = self.fetch(path, reload)
        self.assertEqual(actions, ['builtin', 'reload'] * 2)
        self.assertEqual(success['b']['baseline_id'], 2)
        self.assertEqual(verify.call_count, 3)
        self.assertEqual(self.session.status()['batch_stats'], dict(completed=1, failed=1, shots=3))
        failed, completed = map(json.loads, (self.root / 'batches.jsonl').read_text().splitlines())
        self.assertFalse(failed['ok'])
        self.assertEqual(failed['shots'], [1])
        self.assertEqual(failed['error'], 'ShaderRejected')
        self.assertTrue(completed['ok'])
        self.assertEqual(completed['shots'], [2, 3])

    @patch.object(view.scenes, 'verify')
    def test_telemetry_write_error_cannot_strand_local_queue(self, verify):
        (self.root / 'batches.jsonl').mkdir()
        with patch.object(view.sys, 'stderr') as stream:
            first = self.session.capture(dict(scene='ring'))
            stream.write.assert_called()
        self.assertFalse(self.session.status()['busy'])
        self.assertTrue(self.alive)
        (self.root / 'batches.jsonl').rmdir()
        second = self.session.capture(dict(scene='ring'))
        self.assertEqual((first['id'], second['id']), (1, 2))
        self.assertEqual(self.session.status()['batch_stats'], dict(completed=2, failed=0, shots=2))

    @patch.object(view.scenes, 'verify')
    def test_compare_rejects_drift_or_stale_frame(self, verify):
        for key in ('camera.position', 'camera.target', 'camera.fov_y_degrees', 'capture.simulation_tick',
                    'capture.world_generation', 'capture.frame_id'):
            with self.subTest(key=key):
                self.alive = True

                def drift(settings, fields):
                    if settings['mode'] == 'clay':
                        fields[key] = '0'

                verify.side_effect = drift
                error = self.fetch('/private/api/compare', '{"scene":"ring","mode":"clay"}', status=503)
                self.assertNotIn('b', error)
                self.assertEqual(self.fetch('/private/api/status')['history'][-1], error['a'])
                self.assertNotIn('baseline_id', error['a'])
                self.assertFalse(self.alive)

    def test_shader_cli(self):
        parse = cli.parser().parse_args
        self.assertTrue(parse(['debug-view', 'serve', '--shader-preview']).shader_preview)
        self.server.prefix = '/' + 'a' * 32 + '/'
        url = f'http://127.0.0.1:{self.server.server_port}{self.server.prefix}'
        view.publish(self.root / 'session.json', dict(url=url))
        args = parse(['debug-view', 'capture', 'canyon', '--run-dir', str(self.root), '--shader', 'reload'])
        with self.assertRaisesRegex(ValueError, '--shader-preview'):
            view.client(args)
        self.assertEqual(self.calls, [])

    @patch.object(view.scenes, 'verify')
    def test_fifo_and_gpu_lease(self, verify):
        def submit(scene):
            return self.fetch('/private/api/capture', json.dumps(dict(scene=scene)))

        with ThreadPoolExecutor(2) as pool, self.lock.open('a') as handle:
            fcntl.flock(handle, fcntl.LOCK_EX)
            jobs = []
            for index, scene in enumerate(('ring', 'canyon')):
                jobs.append(pool.submit(submit, scene))
                for _ in range(100):
                    state = self.fetch('/private/api/status')
                    if state['busy'] and state['queued'] == index:
                        break
                    time.sleep(0.01)
                else:
                    self.fail('status did not reflect the waiting clients')
            self.assertEqual(self.calls, [])
            fcntl.flock(handle, fcntl.LOCK_UN)
            records = [job.result() for job in jobs]
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            self.assertEqual([r['id'] for r in records], [1, 2])
            self.assertEqual(self.fetch('/private/api/status')['history'], records)
            self.assertEqual(self.fetch('/private/shots/2.png'), b'2')
            self.assertTrue((self.root / records[1]['report']).samefile(self.root / 'frame2.txt'))
            self.assertIn('surface monument ring', self.calls[0])
            self.assertIn('surface address', self.calls[1])
        verify.side_effect = RuntimeError('bad frame')
        for _ in range(2):
            self.fetch('/private/api/capture', '{"scene":"forest"}', status=503)
        self.assertFalse(self.fetch('/private/api/status')['alive'])
        self.assertEqual(len(self.calls), 3)
        self.assertEqual(len((self.root / 'history.jsonl').read_text().splitlines()), 2)


if __name__ == '__main__':
    unittest.main()
