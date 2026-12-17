"""One hidden Voxelcraft process for serialized, single-capture DSL blocks."""

import os
from pathlib import Path
import queue
import re
import select
import subprocess
import threading
import time


class Engine:
    def __init__(self, binary: Path, root: Path, run_dir: Path, resolution: str,
                 startup: str, timeout: float):
        self.directory = run_dir.resolve()
        self.timeout = timeout
        self._events = queue.Queue()
        self._lock = threading.Lock()
        self._seen = set()
        (self.directory / 'assets').symlink_to(root.resolve() / 'assets', target_is_directory=True)
        startup = startup.rstrip() + '\n'
        (self.directory / 'start.dsl').write_text(startup)
        self._replay = self.directory / 'replay.dsl'
        self._replay.write_text(startup)
        self._child = subprocess.Popen(
            [binary.resolve(), '--debug-resolution', resolution, '--debug-script', 'start.dsl',
             '--debug-stdin', '--debug-on-demand'], cwd=self.directory,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.pid = self._child.pid
        self._reader = threading.Thread(target=self._drain, daemon=True)
        try:
            os.set_blocking(self._child.stdin.fileno(), False)
            self._reader.start()
            self._wait('start.dsl')
        except BaseException:
            self.close()
            raise

    @property
    def alive(self):
        return not self._child.stdin.closed and self._child.poll() is None

    def _drain(self):
        # Keep the pipe flowing even when no client is waiting for a reply.
        try:
            with (self.directory / 'game.log').open('xb', buffering=0) as log:
                for line in self._child.stdout:
                    log.write(line)
                    if line.startswith((b'DEBUG_SCRIPT ', b'DEBUG_CONTROL capture ',
                                        b'DEBUG_CONTROL screenshot error ')):
                        self._events.put(line.decode(errors='replace').rstrip())
        except OSError as error:
            self._events.put(error)
        finally:
            self._events.put(None)

    def _wait(self, source):
        # A deferred capture can finish on either side of the terminal reply.
        deadline = time.monotonic() + self.timeout
        done, paths = False, None
        while not done or (source == 'stdin' and not paths):
            try:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise queue.Empty
                line = self._events.get(timeout=remaining)
            except queue.Empty:
                raise RuntimeError(f'{source} 等待游戏回执超时，请检查 game.log') from None
            if line is None:
                raise RuntimeError('游戏输出已关闭，请检查 game.log')
            if isinstance(line, OSError):
                raise line
            if line == f'DEBUG_SCRIPT complete source={source}' and not done:
                done = True
            elif line.startswith('DEBUG_CONTROL capture '):
                match = re.fullmatch(
                    r'DEBUG_CONTROL capture ok png=(screenshots/[\w-]+)\.png report=\1\.txt', line)
                if source != 'stdin' or paths or not match or match[1] in self._seen:
                    raise RuntimeError(f'截图回执错误 {line}')
                self._seen.add(match[1])
                paths = tuple(self.directory / (match[1] + ext) for ext in ('.png', '.txt'))
                for path in paths:
                    if path.resolve() != path or not path.is_file() or not path.stat().st_size:
                        raise RuntimeError(f'截图文件无效 {path.name}')
                # A write interrupted by a full disk can leave a nonempty file.
                with paths[0].open('rb') as png:
                    if png.read(8) != b'\x89PNG\r\n\x1a\n':
                        raise RuntimeError('截图不是 PNG')
                    png.seek(-12, os.SEEK_END)
                    if png.read() != b'\x00\x00\x00\x00IEND\xaeB`\x82':
                        raise RuntimeError('截图未写完')
            elif not line.startswith('DEBUG_SCRIPT loaded '):
                raise RuntimeError(line)
        return paths

    def capture(self, dsl: str) -> tuple[Path, Path]:
        """Send a generated scene as one stdin block. Discard a desynced process."""
        block = f'repeat 1 {{\n{dsl.rstrip()}\n}}\n'.encode()
        if (len(block) > select.PIPE_BUF or any(len(line) >= 2048 for line in block.splitlines())
                or re.search(r'[{}\0]|^\s*exit\b', dsl, re.M)
                or sum(line.strip() == 'screenshot' for line in dsl.splitlines()) != 1):
            raise RuntimeError('需要单张截图的有效调试块')
        try:
            with self._lock:
                if not self.alive:
                    raise RuntimeError('游戏已关闭')
                with self._replay.open('ab') as replay:
                    replay.write(block)
                # PIPE_BUF bounds one atomic write, including when a child hangs.
                if os.write(self._child.stdin.fileno(), block) != len(block):
                    raise RuntimeError('调试块写入不完整')
            return self._wait('stdin')
        except BaseException:
            self.close()
            raise

    def close(self):
        with self._lock:
            if self._child.stdin.closed:
                return
            # EOF stops a hidden debug window. Bound cleanup for stalled frames.
            self._child.stdin.close()
            try:
                self._child.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self._child.kill()
                self._child.wait()
            if self._reader.is_alive():
                self._reader.join()
            self._child.stdout.close()
