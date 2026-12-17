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
from tools.devkit import debug_view as view


class DebugView(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.lock = self.root / 'gpu'
        self.pid, self.alive, self.calls = 101, True, []
        self.session = view.Session(self.root, self, 10, '1280x720', self.lock)
        self.server = view.ThreadingHTTPServer(('127.0.0.1', 0), view.Handler)
        self.server.view, self.server.prefix = self.session, '/private/'
        self.thread = threading.Thread(target=self.server.serve_forever, args=(0.02,))
        self.thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.thread.join)
        self.addCleanup(self.server.shutdown)

    def capture(self, script):
        with self.lock.open('a') as handle, self.assertRaises(BlockingIOError):
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        self.calls.append(script)
        image, report = [self.root / f'frame{len(self.calls)}.{ext}' for ext in ('png', 'txt')]
        image.write_bytes(str(len(self.calls)).encode())
        report.write_text(f'capture.frame_id={len(self.calls)}\ncapture.simulation_tick=42\n')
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
        self.assertEqual(self.calls, [])
        self.assertEqual(self.fetch('/private/api/status')['history'], [])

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
