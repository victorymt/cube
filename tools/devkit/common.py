import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOME = Path(os.environ.get('CUBE_DEV_HOME', ROOT / '.cubetest')).absolute()
RUNS = HOME / 'runs'
RUNNER = ROOT / 'scripts/run-scene.sh'
MARKER = b'voxelcraft-dev-v1\n'


def fields(path):
    return dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)


def runs():
    return sorted((p for p in RUNS.glob('run-*') if not p.is_symlink() and p.is_dir()
                   and not (p / '.complete').is_symlink() and (p / '.complete').is_file()
                   and not (p / 'manifest.txt').is_symlink() and (p / 'manifest.txt').is_file()),
                  key=lambda p: (p / '.complete').stat().st_mtime_ns, reverse=True)


def resolve(name):
    if str(name) == 'latest':
        entries = runs()
        if not entries:
            raise ValueError('没有已完成的 ./dev 回放，请指定运行目录')
        return entries[0]
    return Path(name).resolve(strict=True)


def output(path, name):
    if path:
        return Path(path).absolute()
    base = HOME / 'reports'
    base.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(dir=base)) / name


def run_scene(args, scene):
    # Keep the CPU reservation alive in the runner if this CLI is interrupted.
    pass_fds = ()
    if os.environ.get('CUBE_CPU_LEASE') and os.environ.get('CUBE_CPU_FD'):
        fd = int(os.environ['CUBE_CPU_FD'])
        if not 3 <= fd < 2**31 or not os.get_inheritable(fd):
            raise ValueError('invalid inherited CUBE_CPU_FD')
        pass_fds = (fd,)
    RUNS.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(dir=RUNS, prefix='run-'))
    cmd = [RUNNER, '--run-dir', folder]
    for key in ('resolution', 'timeout', 'append_dsl', 'binary', 'chunk_workers'):
        value = getattr(args, key, None)
        if value is not None:
            cmd += ['--' + key.replace('_', '-'), str(value)]
    for flag in ('trace_frames', 'no_trace', 'interactive', 'simulate'):
        if getattr(args, flag, False):
            cmd.append('--' + flag.replace('_', '-'))
    if Path(scene).is_file():
        cmd += ['--scene-file', Path(scene).resolve()]
    else:
        cmd += ['--', scene]
    status = subprocess.run(cmd, pass_fds=pass_fds).returncode
    if (folder / 'manifest.txt').is_file():
        with (folder / '.complete').open('xb') as marker:
            marker.write(MARKER)
    elif not any(folder.iterdir()):
        folder.rmdir()
    return status, folder
