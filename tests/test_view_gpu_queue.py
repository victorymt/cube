"""Exercise the Debug View queue with real local locks and a simulated game."""
from concurrent.futures import ThreadPoolExecutor
import contextlib
import fcntl
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import cli, debug_view as view


class ViewQueue(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.lock = self.root / 'gpu'
        environment = patch.dict(os.environ, CUBE_GPU_LEASE='', CUBE_GPU_LOCK=str(self.lock))
        environment.start()
        self.addCleanup(environment.stop)
        self.game = Mock(pid=123, alive=True, idle_png=True)
        self.session = view.Session(self.root, self.game, 42, '1280x720', None, gpu_mode='preview')
        self.parse = cli.parser().parse_args

    def test_modes_and_nested_commands(self):
        serve = ['debug-view', 'serve']
        self.assertFalse(self.parse(serve).gpu_queue)
        self.assertTrue(self.parse(serve + ['--gpu-queue']).gpu_queue)
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.parse(serve + ['--gpu-lock', str(self.lock), '--gpu-queue'])
        for size in ('1280x720', '720x1280', '800x480'):
            self.assertEqual(view.queue_mode(size), 'preview')
        for size in ('1280x721', '1920x1080', '3840x2160'):
            self.assertEqual(view.queue_mode(size), 'exclusive')
        with self.assertRaises(ValueError):
            view.queue_mode('720p')
        view.publish(self.root / 'session.json', dict(gpu_scheduled=True))
        with patch.dict(os.environ, CUBE_GPU_LEASE='exclusive'):
            with self.assertRaisesRegex(ValueError, '外层队列'):
                view.serve(self.parse(serve))
            with self.assertRaisesRegex(ValueError, '面板已负责'):
                view.client(self.parse(['debug-view', 'capture', 'ring', '--run-dir', str(self.root)]))

    @patch.object(view, 'signal')
    @patch.object(view, 'ThreadingHTTPServer')
    @patch.object(view, 'Engine')
    def test_startup_releases_before_serving(self, engine, server, signal):
        def start(*args, **kwargs):
            self.assertTrue(kwargs['idle_png'])
            job, = view.gpu_queue.snapshot()['jobs']
            self.assertEqual((job['label'], job['mode']), ('debug-view-start', 'exclusive'))
            return self.game

        def serve():
            self.assertEqual(view.gpu_queue.snapshot()['jobs'], [])
            metadata = json.loads((folder / 'session.json').read_text())
            self.assertTrue(metadata['gpu_scheduled'])
            self.assertTrue(metadata['idle_png'])
            self.assertEqual(metadata['startup_min_free_vram_mib'], 3072)
            self.assertEqual(metadata['startup_vram_free_mib'], 4096)
            self.assertEqual(metadata['gpu_lock'], str(self.lock.resolve()))
            self.assertNotIn('gpu_lock', listener.view.status())

        folder = self.root / 'run'
        engine.side_effect = start
        listener = server.return_value.__enter__.return_value
        listener.serve_forever.side_effect = serve
        listener.server_port = 8000
        args = self.parse(['debug-view', 'serve', '--run-dir', str(folder), '--gpu-queue',
                           '--binary', sys.executable, '--resolution', '3840x2160'])
        with contextlib.redirect_stdout(io.StringIO()), patch.object(
                view.gpu_queue, 'free_vram_mib', return_value=4096) as read:
            view.serve(args)
        read.assert_called_once()
        engine.assert_called_once()
        listener.serve_forever.assert_called_once()
        self.game.close.assert_called_once()

    @patch.object(view.scenes, 'verify')
    def test_uhd_resident_uses_one_smaller_check_per_pair_and_keeps_game_on_timeout(self, verify):
        folder = self.root / 'uhd'
        folder.mkdir()
        session = view.Session(folder, self.game, 20, '3840x2160', None, gpu_mode='exclusive')
        with patch.object(view.gpu_queue, 'large_capture', side_effect=TimeoutError('空闲显存不足')):
            with self.assertRaisesRegex(RuntimeError, '显存不足'):
                session.capture(dict(scene='ring'))
        self.game.capture.assert_not_called()
        self.game.close.assert_not_called()

        def capture(block, *, on_cpu=None):
            frame = self.game.capture.call_count
            if on_cpu:
                on_cpu()
            image, report = folder / f'{frame}.png', folder / f'{frame}.txt'
            image.write_bytes(b'frame')
            report.write_text(f'capture.frame_id={frame}\ncapture.simulation_tick=42\n'
                              'capture.world_generation=2\ncamera.fov_y_degrees=70\n'
                              'camera.position=1,2,3\ncamera.target=4,5,6\n')
            return image, report

        self.game.capture.side_effect = capture
        with patch.object(view.gpu_queue, 'free_vram_mib', return_value=1600) as read:
            pair = session.capture(dict(scene='ring'), compare=True)
        read.assert_called_once()
        for shot in (pair['a'], pair['b']):
            self.assertEqual(shot['min_free_vram_mib'], 1536)
            self.assertEqual(shot['vram_free_mib'], 1600)
        self.assertEqual(session.status()['batch_stats'], dict(completed=1, failed=1, shots=2))
        failed, success = map(json.loads, (folder / 'batches.jsonl').read_text().splitlines())
        self.assertFalse(failed['ok'])
        self.assertEqual(failed['error'], 'TimeoutError')
        self.assertNotIn('service_ms', failed)
        self.assertTrue(success['ok'])
        self.assertEqual(session.status()['last_batch'], success)
        self.assertEqual(success['shots'], [1, 2])
        self.assertEqual(success['gpu_wait_ms'], pair['a']['gpu_wait_ms'])

    @unittest.skipUnless(Path('/proc/self/fdinfo').exists(), 'requires Linux fdinfo')
    def test_server_refuses_inherited_flock_before_startup(self):
        dev = Path(__file__).resolve().parents[1] / 'dev'
        for flags in (['--gpu-queue'], ['--gpu-lock', str(self.lock)]):
            folder = self.root / 'nested'
            result = subprocess.run(['flock', '--no-fork', self.lock, sys.executable, '-B', dev,
                                     'debug-view', 'serve', '--run-dir', folder, *flags],
                                    capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 2)
            self.assertIn(b'flock', result.stderr)
            self.assertFalse(folder.exists())

    @unittest.skipUnless(Path('/proc/self/fdinfo').exists(), 'requires Linux fdinfo')
    @patch.object(view, 'HTTPConnection')
    @patch.object(view, 'signal')
    @patch.object(view, 'ThreadingHTTPServer')
    @patch.object(view, 'Engine')
    def test_capture_checks_server_lock_before_sending(self, engine, server, signal, http):
        engine.return_value = self.game
        listener = server.return_value.__enter__.return_value
        listener.server_port = 8000
        response = http.return_value.getresponse.return_value
        response.status, response.read.return_value = 200, '{}'
        alias = self.root / 'alias'
        other = self.root / 'other'
        run = ['--run-dir', str(self.root / 'local')]
        with contextlib.redirect_stdout(io.StringIO()), patch.dict(os.environ, CUBE_GPU_LOCK=str(other)):
            view.serve(self.parse(['debug-view', 'serve', '--gpu-lock', str(self.lock),
                                   '--binary', sys.executable, *run]))
            self.assertNotIn(str(self.lock), json.dumps(listener.view.status()))
            alias.hardlink_to(self.lock)
            capture = self.parse(['debug-view', 'capture', 'ring', *run])
            with alias.open('ab') as held:
                os.set_inheritable(held.fileno(), True)
                fcntl.flock(held, fcntl.LOCK_EX)
                with self.assertRaisesRegex(ValueError, 'flock'):
                    view.client(capture)
                http.assert_not_called()
                view.client(self.parse(['debug-view', 'status', *run]))
            with other.open('ab') as held:
                os.set_inheritable(held.fileno(), True)
                fcntl.flock(held, fcntl.LOCK_EX)
                view.client(capture)
        self.assertEqual([call.args[0] for call in http.return_value.request.call_args_list], ['GET', 'POST'])

    @patch.object(view.scenes, 'verify')
    def test_one_ticket_for_shader_and_capture(self, verify):
        def assert_running(*args):
            self.assertEqual(self.session.status()['gpu']['state'], 'running')

        image, report = self.root / 'a.png', self.root / 'a.txt'
        image.write_bytes(b'frame')
        report.write_text('capture.frame_id=1\n')
        self.session.info['shader_preview'] = True
        self.game.shader.side_effect = assert_running
        def capture(block, *, on_cpu):
            assert_running()
            on_cpu()
            self.assertEqual(self.session.status()['gpu']['state'], 'idle')
            return image, report

        self.game.capture.side_effect = capture
        verify.side_effect = lambda *args: self.assertEqual(self.session.status()['gpu']['state'], 'idle')
        hold = 'import sys; print("locked", flush=True); sys.stdin.readline()'
        with ThreadPoolExecutor(1) as pool, subprocess.Popen(
                ['flock', self.lock, sys.executable, '-c', hold], stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, text=True) as owner:
            self.assertEqual(owner.stdout.readline().strip(), 'locked')
            future = pool.submit(self.session.capture, {'scene': 'ring'})
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                gpu = self.session.status()['gpu']
                if gpu['state'] == 'waiting' and gpu['reason']:
                    break
                time.sleep(.01)
            else:
                self.fail('waiting ticket missing')
            self.assertTrue(gpu['legacy_busy'])
            self.assertEqual(gpu['waiting'], 1)
            self.game.shader.assert_not_called()
            owner.stdin.close()
            owner.wait(timeout=3)
            record = future.result(timeout=4)
        with self.lock.open('ab') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        self.assertAlmostEqual(record['local_queue_ms'] + record['gpu_wait_ms'], record['queue_ms'])
        self.assertGreater(record['gpu_wait_ms'], 0)
        self.assertEqual(json.loads((self.root / 'history.jsonl').read_text()), record)
        verify.assert_called_once()

    @patch.object(view.scenes, 'verify')
    def test_compare_charges_one_real_lease(self, verify):
        def capture(block, *, on_cpu=None):
            self.assertEqual(self.session.status()['gpu']['state'], 'running')
            frame = self.game.capture.call_count
            if frame == 1:
                self.assertIsNone(on_cpu)
            else:
                on_cpu()
                self.assertEqual(view.gpu_queue.snapshot()['jobs'], [])
            image, report = self.root / f'{frame}.png', self.root / f'{frame}.txt'
            image.write_bytes(b'frame')
            report.write_text(f'capture.frame_id={frame}\ncapture.simulation_tick=42\n'
                              'capture.world_generation=2\ncamera.fov_y_degrees=70\n'
                              'camera.position=1,2,3\ncamera.target=4,5,6\n')
            return image, report

        self.game.capture.side_effect = capture
        verify.side_effect = lambda *args: self.assertEqual(self.session.status()['gpu']['state'], 'idle')
        with patch.object(view.gpu_queue, 'lease', wraps=view.gpu_queue.lease) as lease:
            result = self.session.capture(dict(scene='ring', mode='clay'), compare=True)
            lease.assert_called_once_with(mode='preview', label='debug-view-ring')
        self.assertEqual(self.session.status()['gpu']['state'], 'idle')
        a, b = result['a'], result['b']
        self.assertEqual(result['queue_ms'], a['queue_ms'])
        self.assertAlmostEqual(a['local_queue_ms'] + a['gpu_wait_ms'], a['queue_ms'])
        self.assertEqual((b['queue_ms'], b['local_queue_ms'], b['gpu_wait_ms']), (0, 0, 0))
        self.assertAlmostEqual(result['capture_ms'], a['capture_ms'] + b['capture_ms'])
        self.assertEqual([json.loads(line) for line in (self.root / 'history.jsonl').read_text().splitlines()], [a, b])
        self.assertEqual(verify.call_count, 2)
        self.assertEqual(self.session.status()['batch_stats'], dict(completed=1, failed=0, shots=2))

    @patch.object(view.scenes, 'verify')
    def test_late_failure_keeps_a_without_publishing_or_reusing_b(self, verify):
        def capture(block, *, on_cpu=None):
            if on_cpu:
                on_cpu()
                self.assertFalse(view.gpu_queue.snapshot()['jobs'])
                raise RuntimeError('PNG failed')
            image, report = self.root / 'a.png', self.root / 'a.txt'
            image.write_bytes(b'frame')
            report.write_text('capture.frame_id=1\n')
            return image, report

        self.game.capture.side_effect = capture
        self.game.close.side_effect = lambda: setattr(self.game, 'alive', False)
        with self.assertRaises(view.ComparisonFailed):
            self.session.capture(dict(scene='ring', mode='clay'), compare=True)
        with self.assertRaisesRegex(RuntimeError, '游戏已退出'):
            self.session.capture(dict(scene='forest'))
        self.assertEqual(self.game.capture.call_count, 2)
        self.assertEqual(self.session.status()['batch_stats'], dict(completed=0, failed=2, shots=1))
        failed, closed = map(json.loads, (self.root / 'batches.jsonl').read_text().splitlines())
        self.assertTrue(failed['released_on_cpu'])
        self.assertEqual(failed['shots'], [1])
        self.assertEqual(closed['shots'], [])
        self.assertEqual(closed['gpu_wait_ms'], 0)
        self.assertEqual(self.session.status()['last_batch'], closed)

    def test_snapshot_is_private_and_lightweight(self):
        jobs = [dict(pid=os.getpid(), label='private', state='waiting', wait_ms=10, reason='可用内存不足'),
                dict(pid=9999999, label='private', state='running', wait_ms=0, reason='private')]
        sample = dict(age_ms=100, gpu_busy_pct=26, vram_free_mib=1024, mem_available_mib=3000,
                      detail='private')
        state = dict(lock='private', legacy_busy=False, jobs=jobs, sample=sample)
        with patch.object(view.gpu_queue, 'snapshot', return_value=state):
            gpu = self.session.status()['gpu']
        self.assertEqual((gpu['running'], gpu['waiting'], gpu['reason']), (1, 1, '可用内存不足'))
        self.assertEqual(gpu['sample']['gpu_busy_pct'], 26)
        self.assertNotIn('private', json.dumps(gpu))
        self.assertNotIn('9999999', json.dumps(gpu))
        self.game.capture.assert_not_called()

    def test_queue_errors_keep_resident_process(self):
        with patch.object(view.gpu_queue, 'snapshot', side_effect=OSError('private')):
            self.assertTrue(self.session.status()['gpu']['unavailable'])
        with patch.object(view.gpu_queue, 'lease', side_effect=OSError('private')):
            with self.assertRaisesRegex(RuntimeError, 'GPU 排队失败'):
                self.session.capture(dict(scene='ring'))
        self.assertFalse(self.session.status()['busy'])
        self.game.close.assert_not_called()
        self.game.capture.assert_not_called()
        self.session.info['shader_preview'] = True
        self.game.shader.side_effect = view.ShaderRejected('shader_compile')
        with self.assertRaises(view.ShaderRejected):
            self.session.capture(dict(scene='canyon', shader='reload'))
        self.assertEqual(self.session.status()['gpu']['state'], 'idle')
        self.game.close.assert_not_called()


if __name__ == '__main__':
    unittest.main()
