import difflib
from pathlib import Path
import re
import subprocess
import tempfile

from .common import ROOT


def catalog():
    names = {}
    active = False
    doc = (ROOT / 'docs/debug-dsl.md').read_text()
    for line in doc.splitlines():
        if line.startswith('## '):
            active = bool(re.search(r'runtime (namespace|field)|运行时', line, re.I))
        if active and line.startswith('|'):
            cells = line.split('|')
            for span in re.findall(r'`([^`]+)`', cells[1]):
                for name in map(str.strip, span.split(',')):
                    if re.fullmatch(r'[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)*', name):
                        names[name] = ' · '.join(c.strip() for c in cells[2:-1])
    if not names:
        raise ValueError('DSL namespace tables missing')
    # Context-specific resolvers also have fields outside the probe tables.
    for name in re.findall(r'`(player\.manual_input|(?:landform|geology|inventory)\.[a-z_]+(?:\.N)?)`', doc):
        names.setdefault(name, 'Context-specific field · docs/debug-dsl.md')
    for module in ['game_debug_volcano_history', 'game_debug_deposition']:
        source = (ROOT / f'src/app/{module}.c').read_text()
        for key in re.findall(r'"((?:history|deposition)_[a-z_]+)"', source):
            names.setdefault('geology.' + key, module)
    for prefix in ('inventory', 'remainder'):
        for material in ('ash', 'basalt', 'obsidian', 'scoria', 'pumice', 'rhyolite'):
            names[f'geology.{prefix}_{material}'] = 'Geology inventory · number'
    return names


def build_checker(dest):
    units = ['debug_dsl', 'debug_dsl_error', 'debug_control']
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-Isrc',
                    'tools/devkit/dsl_check.c', *(f'src/core/{u}.c' for u in units),
                    '-lm', '-o', dest], cwd=ROOT, check=True)


def diagnostics(binary, source, names):
    records = subprocess.check_output([binary], input=source).decode().splitlines()
    known = set(names)
    local = set()
    for record in records:
        kind, line, column, value = record.split('\t', 3)
        if kind == 'groups':
            groups = value.split(',')
        elif kind == 'let':
            if value in local:
                yield line, column, f'duplicate let {value}'
            local.add(value)
            known.add(value)
        elif kind == 'error':
            yield line, column, value
        elif kind == 'verb' and value.lower() not in groups:
            yield line, column, f'unknown command {value}'
        elif kind == 'ref' and value not in known:
            if re.sub(r'\.[0-9]+$', '.N', value) in names:
                continue
            match = difflib.get_close_matches(value, known, n=1, cutoff=.65)
            hint = f' (did you mean {match[0]}?)' if match else ''
            yield line, column, f'unknown field or variable {value}{hint}'


def check(args):
    paths = set()
    for path in args.files or [ROOT / 'tests/scenes', ROOT / 'docs/visual']:
        if path.is_dir():
            paths.update(path.rglob('*.dsl'))
        else:
            paths.add(path)
    if not paths:
        raise ValueError('no .dsl files')
    names = catalog()
    errors = 0
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'check'
        build_checker(binary)
        for path in sorted(paths):
            with path.open('rb') as f:
                for line, col, message in diagnostics(binary, f.read(1024 * 1024 + 1), names):
                    print(f'{path}:{line}:{col}: {message}')
                    errors += 1
    print(f'{len(paths)} scenes checked, {errors} errors ({len(names)} documented fields)')
    return int(bool(errors))
