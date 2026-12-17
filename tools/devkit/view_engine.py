"""One hidden Voxelcraft process for serialized, single-capture DSL blocks."""

import os
from pathlib import Path
import queue
import re
import select
import subprocess
import threading
import time


class ShaderRejected(RuntimeError):
    """A complete reload failure with the previous program still active."""


class Engine:
    def __init__(self, binary: Path, root: Path, run_dir: Path, resolution: str,
                 startup: str, timeout: float, *, idle_png=False):
        self.directory = run_dir.resolve()
        self.timeout = timeout
        self.idle_png = idle_png
        self._events = queue.Queue()
        self._lock = threading.Lock()
        self._seen = set()
        self._shader = ('builtin', 0)
        (self.directory / 'assets').symlink_to(root.resolve() / 'assets', target_is_directory=True)
        startup = startup.rstrip() + '\n'
        (self.directory / 'start.dsl').write_text(startup)
        self._replay = self.directory / 'replay.dsl'
        self._replay.write_text(startup)
        command = [binary.resolve(), '--debug-resolution', resolution, '--debug-script', 'start.dsl',
                   '--debug-stdin', '--debug-on-demand']
        if self.idle_png:
            command.append('--debug-idle-png')
        self._child = subprocess.Popen(
            command, cwd=self.directory,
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
                    if line.startswith((b'DEBUG_SCRIPT ', b'DEBUG_CONTROL capture ', b'DEBUG_CONTROL render shader ',
                                        b'DEBUG_CONTROL screenshot error ')):
                        self._events.put(line.decode(errors='replace').rstrip('\r\n'))
        except OSError as error:
            self._events.put(error)
        finally:
            self._events.put(None)

    def _reply(self, deadline, source='stdin'):
        while True:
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
            if not line.startswith('DEBUG_SCRIPT loaded '):
                return line

    def _wait(self, source, on_cpu=None):
        # Ordinary captures can finish on either side of the terminal reply.
        # For idle PNG, only complete -> cpu -> ok permits a handoff.
        deadline = time.monotonic() + self.timeout
        done, pending, paths = False, None, None
        while not done or (source == 'stdin' and not paths):
            line = self._reply(deadline, source)
            if line == f'DEBUG_SCRIPT complete source={source}' and not done:
                done = True
            elif line.startswith('DEBUG_CONTROL capture cpu '):
                match = re.fullmatch(r'DEBUG_CONTROL capture cpu png=(screenshots/[\w-]+)\.png', line)
                if (not self.idle_png or source != 'stdin' or not done or pending is not None
                        or not match or match[1] in self._seen):
                    raise RuntimeError(f'截图编码回执错误 {line}')
                pending = match[1]
                for ext in ('.png', '.txt'):
                    path = self.directory / (pending + ext)
                    if path.resolve() != path:
                        raise RuntimeError(f'截图路径无效 {path.name}')
                if on_cpu is not None:
                    on_cpu()
            elif line.startswith('DEBUG_CONTROL capture '):
                match = re.fullmatch(
                    r'DEBUG_CONTROL capture ok png=(screenshots/[\w-]+)\.png report=\1\.txt', line)
                if (source != 'stdin' or paths or not match or match[1] in self._seen
                        or (self.idle_png and match[1] != pending)):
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
            else:
                raise RuntimeError(line)
        return paths

    def _send(self, block):
        with self._lock:
            if not self.alive:
                raise RuntimeError('游戏已关闭')
            with self._replay.open('ab') as replay:
                replay.write(block)
            # PIPE_BUF bounds one atomic write, including when a child hangs.
            if os.write(self._child.stdin.fileno(), block) != len(block):
                raise RuntimeError('调试块写入不完整')

    def shader(self, action: str) -> dict:
        """Run before any camera changes. Only an acknowledged rollback is recoverable."""
        if action not in ('export', 'builtin', 'reload'):
            raise ValueError('unknown shader action')
        active, revision = self._shader
        try:
            self._send(f'repeat 1 {{\nrender shader {action}\n}}\n'.encode())
            deadline = time.monotonic() + self.timeout
            reply = self._reply(deadline)
            if action == 'reload':
                failure = re.fullmatch(
                    rf'DEBUG_CONTROL render shader error action=reload active={active} '
                    rf'revision={revision} reason=([a-z][a-z0-9_]*)', reply)
                if failure:
                    if re.fullmatch(r'DEBUG_SCRIPT error source=stdin line=\d+ column=\d+ '
                                    rf'code=callback message=debug command failed: {failure[1]}',
                                    self._reply(deadline)):
                        raise ShaderRejected(f'重载失败（{failure[1]}）。已保留原着色器，请检查 game.log 后重试')
                    raise RuntimeError('着色器重载失败回执异常，请检查 game.log')
                active, revision = 'preview', revision + 1
            elif action == 'builtin':
                active = 'builtin'
            expected = f'DEBUG_CONTROL render shader ok action={action} active={active} revision={revision}'
            if reply != expected or self._reply(deadline) != 'DEBUG_SCRIPT complete source=stdin':
                raise RuntimeError(f'着色器 {action} 回执异常，请检查 game.log')
            self._shader = active, revision
            return dict(active=active, revision=revision)
        except ShaderRejected:
            raise
        except BaseException:
            self.close()
            raise

    def capture(self, dsl: str, *, on_cpu=None) -> tuple[Path, Path]:
        """Notify the caller at most once on the idle PNG handoff. Always await both files."""
        block = f'repeat 1 {{\n{dsl.rstrip()}\n}}\n'.encode()
        if (len(block) > select.PIPE_BUF or any(len(line) >= 2048 for line in block.splitlines())
                or re.search(r'[{}\0]|^\s*exit\b', dsl, re.M)
                or sum(line.strip() == 'screenshot' for line in dsl.splitlines()) != 1):
            raise RuntimeError('需要单张截图的有效调试块')
        try:
            self._send(block)
            return self._wait('stdin', on_cpu)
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
