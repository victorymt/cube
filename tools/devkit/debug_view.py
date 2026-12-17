"""Local Debug View. One live game, a FIFO of complete views and a read-only gallery."""
from collections import deque
from contextlib import ExitStack, closing, contextmanager
import fcntl
import hashlib
from http.client import HTTPConnection, HTTPException
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import secrets
import signal
import sys
import tempfile
from threading import Condition
from time import monotonic

from . import gpu_queue, view_scenes as scenes
from .common import HOME, ROOT, fields
from .view_engine import Engine, ShaderRejected


DEFAULT = HOME / 'debug-view'
UHD_PIXELS = 3840 * 2160
START_VRAM_MIB = 3072
RESIDENT_VRAM_MIB = 1536


def configure(top, leaf):
    view = top.add_parser('debug-view', help='常驻实机面板与共享截图',
                          epilog='先运行 ./dev debug-view serve，再运行 ./dev debug-view capture ring')
    view.set_defaults(fn=lambda _: view.print_help())
    sub = view.add_subparsers(dest='action')
    start = leaf(sub, 'serve', '启动本机面板，按 Ctrl-C 退出', serve)
    start.add_argument('--binary', type=Path, default=ROOT / 'build/normal/voxelcraft')
    start.add_argument('--resolution', default='1280x720')
    start.add_argument('--port', type=int, default=0, help='默认选择空闲本机端口')
    scheduling = start.add_mutually_exclusive_group()
    scheduling.add_argument('--gpu-lock', type=Path, help='仅启动和拍摄时独占指定的锁文件')
    scheduling.add_argument('--gpu-queue', action='store_true',
                            help='启动和拍摄时加入 ./dev gpu 队列，超过 1280×720 像素时独占')
    start.add_argument('--timeout', type=int, default=420, help='每个调试块的超时秒数')
    start.add_argument('--shader-preview', action='store_true', help='导出地表与水面着色器，在本地编辑后重载')
    status = leaf(sub, 'status', '查看队列和历史，不唤醒游戏', client)
    capture = leaf(sub, 'capture', '用一组完整参数拍摄一张照片', client)
    compare = leaf(sub, 'compare', '连续拍摄同机位内建标准图 A 和指定效果 B', client)
    for command in (capture, compare):
        command.add_argument('scene', choices=scenes.SCENES)
        command.add_argument('--mode', choices=scenes.MODES,
                             help='ring、canyon 仅支持 final、clay、shadow，近景材质请用 hall、cliff 或 forest')
        command.add_argument('--shader', choices=scenes.SHADERS,
                             help='默认使用内建着色器，reload 需要启用 --shader-preview')
        for key, (low, high, _) in scenes.LIMITS.items():
            command.add_argument('--' + key, type=float, help=f'{low} 至 {high}')
    for command in (start, status, capture, compare):
        command.add_argument('--run-dir', type=Path, help='另选会话目录，启动时须为空或不存在')


def elapsed(start):
    return round((monotonic() - start) * 1000, 3)


def pixel_count(resolution):
    match = re.fullmatch(r'([0-9]+)x([0-9]+)', resolution)
    if not match:
        raise ValueError('分辨率格式应为宽x高，例如 1280x720')
    return int(match[1]) * int(match[2])


def queue_mode(resolution):
    return 'preview' if pixel_count(resolution) <= 1280 * 720 else 'exclusive'


@contextmanager
def gpu(lock, mode, task, min_free_mib=0):
    if mode:
        label = 'debug-view-' + task
        lease = (gpu_queue.large_capture(label, min_free_mib) if min_free_mib else
                 gpu_queue.lease(mode=mode, label=label))
        with lease as job:
            yield job
    elif lock is not None:
        with lock.open('ab') as stream:
            fcntl.flock(stream, fcntl.LOCK_EX)
            yield
    else:
        yield


def gpu_status(mode):
    # No sampling on browser polls. Never publish other sessions' labels, paths or PIDs.
    try:
        state = gpu_queue.snapshot()
    except (OSError, ValueError):
        return dict(mode=mode, unavailable=True)
    jobs = state['jobs']
    own = next((job for job in jobs if job['pid'] == os.getpid()), None)
    sample = state.get('sample')
    if sample:
        sample = {key: sample.get(key) for key in ('gpu_busy_pct', 'vram_free_mib', 'mem_available_mib', 'age_ms')}
    return dict(mode=mode, running=sum(job['state'] == 'running' for job in jobs),
                waiting=sum(job['state'] == 'waiting' for job in jobs),
                legacy_busy=state['legacy_busy'], legacy_waiting=state.get('legacy_waiting'),
                state=own['state'] if own else 'idle', reason=own['reason'] if own else '',
                wait_ms=own['wait_ms'] if own else 0, sample=sample)


class ComparisonFailed(RuntimeError):
    def __init__(self, baseline, error):
        super().__init__(f"已保留基准图 #{baseline['id']}，B 采集失败。{error}")
        self.baseline = baseline
        self.status = 422 if isinstance(error, ShaderRejected) else 503


class Session:
    def __init__(self, directory, engine, startup_ms, resolution, gpu_lock, shader_preview=False, gpu_mode=None):
        self.root, self.engine, self.gpu_lock = directory, engine, gpu_lock
        self.gpu_mode = gpu_mode
        self.large = bool(gpu_mode and pixel_count(resolution) >= UHD_PIXELS)
        self.info = dict(pid=engine.pid, startup_ms=startup_ms, resolution=resolution,
                         shader_preview=shader_preview, idle_png=engine.idle_png)
        self.pending = deque()
        self.history = deque(maxlen=48)
        self.batch_stats = dict(completed=0, failed=0, shots=0)
        self.last_batch = None
        self.origin = monotonic()
        self.changed = Condition()
        (directory / 'shots').mkdir()

    def status(self):
        gpu = gpu_status(self.gpu_mode) if self.gpu_mode else None
        with self.changed:
            return dict(self.info, alive=self.engine.alive, busy=bool(self.pending),
                        queued=max(0, len(self.pending)-1), history=list(self.history), gpu=gpu,
                        batch_stats=self.batch_stats.copy(), last_batch=self.last_batch,
                        scenes=scenes.SCENES, modes=scenes.MODES, limits=scenes.LIMITS,
                        supported=scenes.SUPPORTED, nearby=scenes.NEARBY)

    @contextmanager
    def _slot(self, batch, received):
        # The engine can confirm that all draws and the readback are finished
        # before it writes the PNG. Keep the local FIFO ticket until publication.
        with ExitStack() as slot:
            lease = slot.enter_context(gpu(self.gpu_lock, self.gpu_mode, batch['scene'],
                                           RESIDENT_VRAM_MIB if self.large else 0))
            acquired = monotonic()
            batch['queue_ms'] = round((acquired - received) * 1000, 3)

            def on_cpu():
                slot.close()
                batch.update(service_ms=elapsed(acquired), released_on_cpu=True)

            try:
                yield lease, on_cpu if self.info['idle_png'] else None
            finally:
                if 'service_ms' not in batch:
                    slot.close()
                    batch.update(service_ms=elapsed(acquired), released_on_cpu=False)

    def _shoot(self, settings, scene, on_cpu=None):
        block = scenes.script(settings, scene)
        start = monotonic()
        shader = self.engine.shader(settings['shader']) if self.info['shader_preview'] else None
        image, report = self.engine.capture(block, on_cpu=on_cpu)
        return image, report, shader, elapsed(start)

    def _publish(self, settings, previous, shot, queue_ms, local_ms, lease, paired=False):
        image, report, shader, capture_ms = shot
        values = fields(report)
        scenes.verify(settings, values)
        if previous and previous['settings']['scene'] == settings['scene']:
            for key in ('camera.position', 'camera.target', 'capture.simulation_tick'):
                if values.get(key) != previous['fields'].get(key):
                    raise RuntimeError(f'同机位状态变化 {key}')
        index = previous['id'] + 1 if previous else 1
        record = dict(id=index, settings=settings, queue_ms=queue_ms, capture_ms=capture_ms,
                      image=f'shots/{index}.png', report=f'shots/{index}.txt',
                      fields={k: v for k, v in values.items()
                              if k.startswith(('camera.', 'capture.', 'render.coverage.'))})
        if self.gpu_mode:
            record.update(local_queue_ms=local_ms, gpu_wait_ms=round(queue_ms - local_ms, 3))
        if self.large:
            record.update(min_free_vram_mib=RESIDENT_VRAM_MIB, vram_free_mib=lease.vram_free_mib)
        if paired:
            for key in ('camera.fov_y_degrees', 'capture.world_generation'):
                if not values.get(key) or values[key] != previous['fields'].get(key):
                    raise RuntimeError(f'对照图状态变化 {key}')
            frame = 'capture.frame_id'
            before, after = previous['fields'].get(frame, ''), values.get(frame, '')
            if not before.isdecimal() or not after.isdecimal() or int(after) <= int(before):
                raise RuntimeError('对照图帧号未递增')
            record['baseline_id'] = previous['id']
        if shader:
            record['shader'] = shader
        # Keep the game's originals in place. Names there are allocated by
        # looking for unused slots in the current second.
        for key, path in (('image', image), ('report', report)):
            (self.root / record[key]).hardlink_to(path)
        with (self.root / 'history.jsonl').open('a') as output:
            print(json.dumps(record), file=output)
        with self.changed:
            self.history.append(record)
            self.batch_stats['shots'] += 1
        return record

    def capture(self, payload, *, compare=False):
        settings = scenes.options(payload)
        if self.info['shader_preview']:
            settings.setdefault('shader', 'builtin')
        elif settings.get('shader') == 'reload':
            raise ValueError('请使用 --shader-preview 启动服务')
        received, ticket = monotonic(), object()
        with self.changed:
            if len(self.pending) >= 16:
                raise RuntimeError('队列已满，请稍后重试')
            self.pending.append(ticket)
            self.changed.wait_for(lambda: self.pending[0] is ticket)
        previous = self.history[-1] if self.history else None
        scene = previous['settings']['scene'] if previous else None
        local_ms = elapsed(received)
        batch = dict(scene=settings['scene'], compare=compare, ok=False,
                     submitted_ms=round((received - self.origin) * 1000, 3), local_queue_ms=local_ms)
        first = baseline = record = None
        try:
            if not self.engine.alive:
                batch['queue_ms'] = local_ms
                raise RuntimeError('游戏已退出，请查看 game.log 后重启服务')
            try:
                with self._slot(batch, received) as (lease, on_cpu):
                    queue_ms = batch['queue_ms']
                    if compare:
                        standard = scenes.options(dict(scene=settings['scene'], fov=settings['fov']))
                        if self.info['shader_preview']:
                            standard['shader'] = 'builtin'
                        first = self._shoot(standard, scene)
                        scene = standard['scene']
                    shot = self._shoot(settings, scene, on_cpu)
            finally:
                # Release even a paired lease before inspecting reports and publishing files.
                # The local ticket still guards the camera and preserves A if B failed.
                if first is not None:
                    baseline = self._publish(standard, previous, first, queue_ms, local_ms, lease)
                    previous = baseline
                    local_ms = queue_ms = 0
            record = self._publish(settings, previous, shot, queue_ms, local_ms, lease, paired=compare)
            batch['ok'] = True
            if compare:
                return dict(a=baseline, b=record, queue_ms=baseline['queue_ms'],
                            capture_ms=round(baseline['capture_ms'] + record['capture_ms'], 3))
            return record
        except (OSError, RuntimeError, ValueError) as error:
            batch['error'] = type(error).__name__
            if self.gpu_mode and 'queue_ms' not in batch and self.engine.alive:
                if isinstance(error, TimeoutError):
                    raise RuntimeError(str(error)) from None
                raise RuntimeError('GPU 排队失败，请检查 ./dev gpu status 后重试') from None
            if not isinstance(error, ShaderRejected):
                # After an incomplete block the camera and the published state may differ.
                self.engine.close()
            if baseline:
                raise ComparisonFailed(baseline, error) from error
            raise
        finally:
            self._finish_batch(batch, received, baseline, record)

    def _finish_batch(self, batch, received, baseline, record):
        batch['shots'] = [shot['id'] for shot in (baseline, record) if shot]
        batch['total_ms'] = elapsed(received)
        batch.setdefault('queue_ms', batch['total_ms'])
        if self.gpu_mode:
            batch['gpu_wait_ms'] = round(batch['queue_ms'] - batch['local_queue_ms'], 3)
        try:
            with (self.root / 'batches.jsonl').open('a') as output:
                print(json.dumps(batch), file=output)
        except OSError as exc:
            print(f'Debug View 批次记录写入失败，{exc}', file=sys.stderr)
        finally:
            with self.changed:
                self.last_batch = batch
                self.batch_stats['completed' if batch['ok'] else 'failed'] += 1
                self.pending.popleft()
                self.changed.notify_all()


class Handler(BaseHTTPRequestHandler):
    timeout = 10

    def log_message(self, *args):
        pass  # Keep the private URL out of per-request logs.

    def route(self):
        host = f'127.0.0.1:{self.server.server_port}'
        if (self.headers.get_all('Host') == [host] and self.path.startswith(self.server.prefix)
                and self.headers.get('Origin', 'http://' + host) == 'http://' + host):
            return self.path[len(self.server.prefix):]
        return None

    def send(self, code, data, mime='application/json'):
        if mime == 'application/json':
            data = json.dumps(data).encode()
        self.send_response(code)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Referrer-Policy', 'no-referrer')
        self.send_header('Content-Security-Policy',
                         "default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                         "frame-ancestors 'none'; base-uri 'none'; object-src 'none'")
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        path = self.route()
        view = self.server.view
        if path == '':
            return self.send(200, Path(__file__).with_suffix('.html').read_bytes(), 'text/html; charset=utf-8')
        if path == 'api/status':
            return self.send(200, view.status())
        if path and re.fullmatch(r'shots/[1-9][0-9]*\.(png|txt)', path):
            file = view.root / path
            if file.is_file() and file.resolve() == file:
                mime = 'image/png' if path.endswith('.png') else 'text/plain; charset=utf-8'
                return self.send(200, file.read_bytes(), mime)
        self.send(404, {'error': '找不到此资源'})

    def do_POST(self):
        path = self.route()
        if path not in ('api/capture', 'api/compare'):
            return self.send(404, {'error': '找不到此操作'})
        size = self.headers.get('Content-Length', '')
        if (self.headers.get_content_type() != 'application/json' or 'Transfer-Encoding' in self.headers
                or not re.fullmatch('[0-9]{1,4}', size) or int(size) > 1024):
            return self.send(400, {'error': '请提交一组 JSON 参数'})
        try:
            payload = json.loads(self.rfile.read(int(size)))
            record = self.server.view.capture(payload, compare=path == 'api/compare')
        except ComparisonFailed as error:
            return self.send(error.status, {'error': str(error), 'a': error.baseline})
        except ShaderRejected as error:
            return self.send(422, {'error': str(error)})
        except (ValueError, RecursionError) as error:
            return self.send(400, {'error': str(error)})
        except (OSError, RuntimeError) as error:
            return self.send(503, {'error': str(error)})
        self.send(200, record)


def publish(path, value):
    temp = path.with_suffix('.tmp')
    temp.write_text(json.dumps(value) + '\n')
    temp.replace(path)


def serve(args):
    if not 0 <= args.port <= 65535 or args.timeout < 1:
        raise ValueError('需要有效端口号与正的超时秒数')
    if os.environ.get('CUBE_GPU_LEASE') or os.environ.get('CUBE_CPU_LEASE'):
        raise ValueError('常驻面板会长期占用外层队列，请直接运行 ./dev debug-view serve --gpu-queue')
    mode = queue_mode(args.resolution) if args.gpu_queue else None
    lock = gpu_queue.lock_path(args.gpu_lock) if mode or args.gpu_lock else None
    if lock is not None:
        gpu_queue.check_inherited_lock(lock)
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    home = (args.run_dir or DEFAULT).resolve()
    home.mkdir(mode=0o700, parents=True, exist_ok=True)
    if args.run_dir and any(home.iterdir()):
        raise ValueError('会话目录须为空')
    with (home / '.lock').open('a') as owner:
        try:
            fcntl.flock(owner, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise ValueError('此处已有服务，请用 ./dev debug-view status 连接') from None
        directory = home if args.run_dir else Path(tempfile.mkdtemp(dir=home, prefix='run-'))
        print(f'Debug View · {directory}', flush=True)
        with ThreadingHTTPServer(('127.0.0.1', args.port), Handler) as server:
            server.prefix = '/' + secrets.token_hex(16) + '/'
            url = f'http://127.0.0.1:{server.server_port}{server.prefix}'
            submitted = monotonic()
            try:
                large = bool(mode and pixel_count(args.resolution) >= UHD_PIXELS)
                with gpu(args.gpu_lock, mode, 'start', START_VRAM_MIB if large else 0) as lease:
                    startup_queue_ms = elapsed(submitted)
                    digest = hashlib.sha256(args.binary.read_bytes()).hexdigest()
                    start = monotonic()
                    engine = Engine(args.binary, ROOT, directory, args.resolution, scenes.STARTUP, args.timeout,
                                    idle_png=bool(mode or args.gpu_lock))
                    if args.shader_preview:
                        engine.shader('export')
                    startup_ms = elapsed(start)
            except RuntimeError as error:
                raise ValueError(error) from error
            with closing(engine):
                server.view = Session(directory, engine, startup_ms, args.resolution, args.gpu_lock,
                                      args.shader_preview, mode)
                server.view.info.update(binary_sha256=digest, startup_queue_ms=startup_queue_ms,
                                        gpu_scheduled=bool(mode or args.gpu_lock))
                if large:
                    server.view.info.update(startup_min_free_vram_mib=START_VRAM_MIB,
                                            startup_vram_free_mib=lease.vram_free_mib)
                info = dict(server.view.info, url=url, directory=str(directory), binary=str(args.binary.resolve()))
                if lock is not None:
                    # Only local clients need the server's path. Keep it out of HTTP status.
                    info['gpu_lock'] = str(lock)
                publish(directory / 'session.json', info)
                if not args.run_dir:
                    publish(home / 'session.json', info)
                print(f'{url}   Ctrl-C 退出', flush=True)
                server.serve_forever()


def client(args):
    path = (args.run_dir or DEFAULT) / 'session.json'
    if not path.is_file():
        raise ValueError('请先运行 ./dev debug-view serve 或指定已有 --run-dir')
    info = json.loads(path.read_text())
    if args.action != 'status' and info.get('gpu_scheduled'):
        if os.environ.get('CUBE_GPU_LEASE') or os.environ.get('CUBE_CPU_LEASE'):
            raise ValueError('面板已负责 GPU 排队，请直接提交采集请求')
        if info.get('gpu_lock'):
            gpu_queue.check_inherited_lock(Path(info['gpu_lock']))
    endpoint = re.fullmatch(r'http://127\.0\.0\.1:([0-9]{1,5})(/[a-f0-9]{32}/)', info['url'])
    if not endpoint or int(endpoint[1]) > 65535:
        raise ValueError('无效会话地址')
    route = endpoint[2] + 'api/' + args.action
    try:
        with closing(HTTPConnection('127.0.0.1', int(endpoint[1]), timeout=1200)) as http:
            if args.action == 'status':
                http.request('GET', route)
            else:
                payload = {k: vars(args)[k] for k in ('scene', 'mode', 'shader', *scenes.LIMITS)
                           if vars(args)[k] is not None}
                http.request('POST', route, json.dumps(scenes.options(payload)), {'Content-Type': 'application/json'})
            response = http.getresponse()
            data = json.loads(response.read())
    except HTTPException as error:
        raise ValueError(f'调试服务断开 {error}') from error
    if response.status != 200:
        raise ValueError(data.get('error', '请求失败'))
    print(json.dumps(data))
