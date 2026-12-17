"""Admission invariants for CPU tickets. No game, display or device is required."""
import contextlib
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import cli, cpu_queue as queue, debug_view, job_queue


class CpuQueue(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.path = self.root / 'queue'
        self.folder = queue._folder(self.path)

    def test_choose_idlest_unreserved_logical_cpus_in_mask(self):
        sample = dict(cpu_idle={'0': .98, '1': .1, '2': .6, '3': .9, '4': .3})
        active = [dict(cpus=[3])]
        self.assertEqual(queue._assign({1, 2, 3, 4}, 2, active, sample), [2, 4])
        self.assertEqual(queue._assign({1, 3}, 2, active, sample), [])

    def test_departure_during_probe_requires_a_new_decision(self):
        request = dict(profile='survey', cores=1, ram_mib=128)
        calls = []

        def probe(budget, pending, active):
            calls.append([job['label'] for job in active])
            budget.sample = dict(timestamp=queue.monotonic(), cpu_idle={'1': .9, '2': .1})
            if len(calls) == 1:
                first.close()
            return ''

        with queue.ticket_for(self.folder, label='first', cpus=[1], **request) as (first, row):
            with queue._gate(self.folder):
                row.update(started=queue.monotonic())
                queue._write(first, row)
            with queue.ticket_for(self.folder, label='next', cpus=[], **request) as (ticket, row):
                with patch.object(queue.CpuBudget, 'check', probe), patch.object(queue, 'sleep'):
                    queue._acquire(self.folder, ticket, row, {1, 2}, 3)
                self.assertEqual(calls, [['first'], []])
                with patch.object(queue, 'CpuBudget', side_effect=AssertionError):
                    data = queue.snapshot(self.path)
                job, = data['jobs']
                self.assertEqual((job['cpus'], job['state']), ([1], 'running'))
                self.assertGreaterEqual(data['sample']['age_ms'], 0)
        self.assertIsNone(queue.snapshot(self.path)['sample'])

    def test_reject_symlink_and_recover_from_interrupted_ticket_creation(self):
        alias = self.root / 'alias'
        alias.symlink_to(self.path, target_is_directory=True)
        with self.assertRaises(ValueError):
            queue.snapshot(alias)
        with patch.object(job_queue, '_write', side_effect=OSError('full')):
            with self.assertRaisesRegex(OSError, 'full'), queue.ticket_for(self.folder):
                self.fail('entered the queue')
        self.assertEqual(queue.snapshot(self.path)['jobs'], [])

    @patch.object(os, 'nice', return_value=10)
    @patch.object(os, 'sched_setaffinity')
    @patch.object(os, 'sched_getaffinity', return_value={3})
    @patch.object(queue.CpuBudget, 'check', return_value='')
    def test_status_in_child_uses_the_explicit_queue(self, *_):
        args = cli.parser().parse_args(['cpu', 'run', '--queue', str(self.path), '--profile', 'survey',
                                        '--', './dev', 'cpu', 'status', '--json'])

        def execute(program, argv, env):
            with patch.dict(os.environ, env):
                job, = queue.snapshot()['jobs']
                self.assertEqual((job['profile'], job['cpus']), ('survey', [3]))

        with patch.dict(os.environ, CUBE_CPU_QUEUE=str(self.root / 'other'), CUBE_CPU_LEASE='',
                        CUBE_GPU_LEASE='', CUBE_GPU_LOCK=str(self.root / 'gpu')):
            with patch.object(os, 'execvpe', side_effect=execute) as child:
                args.fn(args)
                child.assert_called_once()

    @patch.dict(os.environ, CUBE_CPU_LEASE='survey', CUBE_GPU_LEASE='')
    def test_cpu_job_can_read_scheduled_debug_view_but_cannot_queue(self):
        parse = cli.parser().parse_args
        url = 'http://127.0.0.1:1234/' + '0' * 32 + '/'
        debug_view.publish(self.root / 'session.json', dict(gpu_scheduled=True, url=url))
        with self.assertRaisesRegex(ValueError, '外层队列'):
            debug_view.serve(parse(['debug-view', 'serve', '--gpu-queue']))
        with self.assertRaisesRegex(ValueError, '面板已负责'):
            debug_view.client(parse(['debug-view', 'capture', 'ring', '--run-dir', str(self.root)]))
        with patch.object(debug_view, 'HTTPConnection') as connection, contextlib.redirect_stdout(io.StringIO()):
            response = connection.return_value.getresponse.return_value
            response.status = 200
            response.read.return_value = b'{}'
            debug_view.client(parse(['debug-view', 'status', '--run-dir', str(self.root)]))
            connection.return_value.request.assert_called_once_with('GET', '/' + '0' * 32 + '/api/status')


if __name__ == '__main__':
    unittest.main()
