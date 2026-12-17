"""Exercise six captures from several CLI clients and one live renderer."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import fcntl
import json
from pathlib import Path
import signal
import subprocess
import tempfile
import time
from urllib.parse import urljoin
from urllib.request import ProxyHandler, build_opener

from validate_png import decode_png


ROOT = Path(__file__).resolve().parents[1]
DEV = [ROOT / 'dev', 'debug-view']


def verify(run, session, records):
    http = build_opener(ProxyHandler({}))
    reports, samples = [], []
    for record in records:
        image, report = (run / record[key] for key in ('image', 'report'))
        for key, path in [('image', image), ('report', report)]:
            with http.open(urljoin(session['url'], record[key]), timeout=10) as reply:
                assert reply.read() == path.read_bytes(), path
        fields = dict(line.split('=', 1) for line in report.read_text().splitlines() if '=' in line)
        assert image.samefile(run / fields['image.path']), report
        assert fields['camera.photo'] == 'true' and fields['camera.inside_solid'] == 'false', report
        settings = record['settings']
        assert fields['render.debug_mode'] == settings['mode'], report
        assert float(fields['camera.fov_y_degrees']) == settings['fov'], report
        for key in ('exposure', 'fog', 'light'):
            assert float(fields[f'camera.{key}']) == settings[key], (report, key)
        assert fields['capture.frame_id'] == record['fields']['capture.frame_id'], report
        assert fields['camera.position'] == record['fields']['camera.position'], report
        phases = [f'capture.{name}_ms' for name in ('prepare', 'render', 'readback', 'encode', 'write')]
        assert all(fields[k] == record['fields'][k] and float(fields[k]) > 0 for k in phases), report
        assert sum(float(fields[k]) for k in phases) <= record['capture_ms'] + .01, report
        reports.append(fields)
        width, height, stride, rows = decode_png(image)
        assert (width, height) == (1280, 720), image
        rgb = bytes(c for row in rows[::8] for x in range(0, width * stride, 8 * stride)
                    for c in row[x:x + 3])
        assert max(rgb) - min(rgb) > 24, image
        samples.append(rgb)
    assert len({r['camera.position'] for r in reports}) == 3
    for key in ('camera.position', 'camera.target', 'capture.simulation_tick'):
        assert len({r[key] for r in reports[:3]}) == 1, key
        assert reports[3][key] == reports[4][key], key
    assert len({r['capture.world_generation'] for r in reports}) == 1
    frames = [int(r['capture.frame_id']) for r in reports]
    assert frames == sorted(set(frames)), frames
    # Clouds may still settle. The reset frame should resemble A much more than B.
    modified, restored = [sum(abs(a - b) for a, b in zip(samples[0], shot)) / len(shot)
                          for shot in samples[1:3]]
    assert modified > 8 and restored < modified / 3, (modified, restored)
    assert len({samples[i] for i in (0, 1, 3, 4, 5)}) == 5, 'duplicate images under different camera settings'
    print(f'Frames {frames}, mean RGB difference after tuning {modified:.2f}, reset {restored:.2f}')


def exercise(run, session):
    def client(*args, reject=False):
        result = subprocess.run([*DEV, *args, '--run-dir', run], cwd=ROOT, timeout=600,
                                capture_output=True, text=True)
        assert result.returncode == (2 if reject else 0), (args, result.stderr)
        if not reject:
            return json.loads(result.stdout)

    def capture(scene, *args):
        record = client('capture', scene, *args)
        assert record['settings']['scene'] == scene, record
        return record

    def wait_for_queue(queued):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            state = client('status')
            if state['busy'] and state['queued'] == queued:
                return
            time.sleep(.02)
        raise AssertionError(f'missing local queue depth {queued}')

    before = capture('ring')
    changed = capture('ring', '--mode', 'clay', '--light', '0.5', '--fog', '0.125',
                      '--exposure', '-1', '--fov', '50')
    client('capture', 'ring', '--fov', '999', reject=True)
    reset = capture('ring')
    assert before['settings'] == reset['settings']
    assert changed['settings'] == dict(scene='ring', mode='clay', light=0.5, fog=0.125, exposure=-1, fov=50)
    client('compare', 'canyon', '--shader', 'reload', reject=True)
    client('compare', 'canyon', '--mode', 'albedo', reject=True)
    # Hold the first request at the renderer gate until a second client is
    # waiting to switch scenes. A split A/B implementation lets it cut in.
    with ThreadPoolExecutor(max_workers=2) as pool, (run / 'test.lock').open('ab') as gate:
        fcntl.flock(gate, fcntl.LOCK_EX)
        pair = pool.submit(client, 'compare', 'canyon', '--mode', 'clay', '--fov', '50', '--light', '0.5')
        wait_for_queue(0)
        other = pool.submit(capture, 'forest')
        wait_for_queue(1)
    result, forest = pair.result(), other.result()
    a, b = result['a'], result['b']
    assert b['baseline_id'] == a['id']
    assert a['settings'] == dict(scene='canyon', mode='final', fov=50, light=1, fog=0, exposure=0)
    assert b['settings'] == dict(a['settings'], mode='clay', light=0.5)
    assert result['queue_ms'] == a['queue_ms'] and b['queue_ms'] == 0
    assert result['capture_ms'] == round(a['capture_ms'] + b['capture_ms'], 3)
    records = [before, changed, reset, a, b, forest]
    status = client('status')
    assert status['pid'] == session['pid'] and status['alive']
    assert session['idle_png'] and status['idle_png']
    assert not status['busy'] and status['queued'] == 0
    assert status['history'] == records
    assert status['batch_stats'] == dict(completed=5, failed=0, shots=6)
    batches = [json.loads(line) for line in (run / 'batches.jsonl').read_text().splitlines()]
    assert [b['shots'] for b in batches] == [[1], [2], [3], [4, 5], [6]]
    assert status['last_batch'] == batches[-1]
    for batch in batches:
        assert batch['ok'] and batch['queue_ms'] >= batch['local_queue_ms'] >= 0
        assert batch['released_on_cpu']
        assert batch['total_ms'] + .01 >= batch['queue_ms'] + batch['service_ms']
        assert batch['queue_ms'] == records[batch['shots'][0] - 1]['queue_ms']
        # A complete comparison stays under a single lease through the first PNG.
        first = records[batch['shots'][0] - 1]
        if batch['compare']:
            assert batch['service_ms'] >= first['capture_ms']
    assert [r['id'] for r in records] == list(range(1, 7))
    for shot in [reset, forest]:
        scene = shot['settings']['scene']
        assert shot['settings'] == dict(scene=scene, mode='final', light=1, fog=0, exposure=0,
                                         fov=status['scenes'][scene])
    verify(run, session, records)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/normal/voxelcraft')
    parser.add_argument('--run-dir', type=Path)
    args = parser.parse_args()
    run = args.run_dir.resolve() if args.run_dir else Path(tempfile.mkdtemp(prefix='debug-view-')) / 'run'
    assert not run.exists(), run
    print(f'Debug View artifacts {run}', flush=True)
    server = subprocess.Popen([*DEV, 'serve', '--binary', args.binary.resolve(), '--run-dir', run,
                               '--gpu-lock', run / 'test.lock'], cwd=ROOT)
    try:
        deadline = time.monotonic() + 450
        while not (run / 'session.json').exists():
            assert server.poll() is None and time.monotonic() < deadline, run
            time.sleep(0.1)
        session = json.loads((run / 'session.json').read_text())
        game = Path('/proc', str(session['pid']))
        assert (game / 'exe').samefile(args.binary)
        exercise(run, session)
    finally:
        server.send_signal(signal.SIGINT)
        try:
            server.wait(timeout=20)
        except subprocess.TimeoutExpired:
            server.kill()
            server.wait()
            raise
    assert server.returncode in (0, 130) and not game.exists(), (server.returncode, game)
    print('Debug View passed one renderer, six captures, reset, uninterrupted A/B and shutdown')


if __name__ == '__main__':
    main()
