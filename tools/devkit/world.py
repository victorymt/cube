import hashlib
from pathlib import Path
import shlex
import subprocess
import tempfile

from .common import ROOT, fields


def build(binary):
    config = ROOT / 'build/normal/.build-config'
    if not config.is_file():
        raise ValueError('请先运行 make voxelcraft 生成 raylib 构建配置')
    units = ['surface_cube', 'surface_topology', 'surface_topology_version', 'surface_pose',
             'world_location', 'save_format', 'cube_address_save']
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-Isrc',
                    *shlex.split(fields(config).get('RAYLIB_CFLAGS', '')),
                    '-DRAYMATH_STATIC_INLINE', '-ffunction-sections', '-fdata-sections', 'tools/devkit/world.c',
                    *(f'src/world/{u}.c' for u in units), '-Wl,--gc-sections', '-lm', '-o', binary],
                   cwd=ROOT, check=True)


def inspect(binary, path):
    if not path.is_file():
        raise ValueError(f'请指定存档文件 {path}')
    with path.open('rb') as f:
        result = subprocess.run([binary], stdin=f, capture_output=True, text=True)
        if result.returncode:
            raise ValueError(f'{path}: {result.stderr.strip()}')
        data = {}
        for line in result.stdout.splitlines():
            key, value = line.split('=', 1)
            if key in data:
                raise ValueError(f'{path}: duplicate {key}')
            data[key] = value
        f.seek(int(data['prefix.bytes']))
        tail = hashlib.sha256()
        for chunk in iter(lambda: f.read(65536), b''):
            tail.update(chunk)
        data['unparsed.bytes'] = str(f.tell() - int(data['prefix.bytes']))
        data['unparsed.sha256'] = tail.hexdigest()
    return data


def run(args):
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'world'
        if args.command == 'coord':
            numbers = [args.face, args.u, args.v, args.radial]
            if not 0 <= args.body < 2**32 or any(not -2**31 <= n < 2**31 for n in numbers):
                raise ValueError('坐标超出 32 位整数范围')
            build(binary)
            return subprocess.call([binary, str(args.body), *map(str, numbers)])
        build(binary)
        a = inspect(binary, args.path)
        if args.action == 'inspect':
            for key, value in a.items():
                if args.edits or not key.startswith('edit.'):
                    print(f'{key}={value}')
        else:
            b = inspect(binary, args.other)
            changes = sorted(k for k in a.keys() | b.keys() if a.get(k) != b.get(k))
            for key in changes:
                print(f'{key}: {a.get(key, "∅")} -> {b.get(key, "∅")}')
            print(f'{len(changes)} changed fields (V30 prefix + unparsed tail digest)')
