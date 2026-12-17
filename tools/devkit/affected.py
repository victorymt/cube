from pathlib import Path
import shlex
import subprocess

from .common import ROOT


def changed(ref):
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip('\0').split('\0')
    tracked = git('diff', '--name-only', '-z', '--no-renames', '--end-of-options', ref, '--')
    new = git('ls-files', '-o', '--exclude-standard', '-z', '--', 'src', 'tests', 'tools',
              'docs', 'scripts', 'mk', 'plugins', 'dev')
    return set(filter(None, tracked + new))


def manifest():
    # Ask make to expand define_test and all of its source groups.
    query = ('.PHONY: dev-list-tests\ndev-list-tests:\n'
             '\t@$(foreach t,$(TEST_BINARY_NAMES),$(info TEST $(t) $(TEST_SOURCES_$(t)))) true\n')
    text = subprocess.check_output(['make', '-s', '--no-print-directory', '-f', 'Makefile',
                                    '-f', '-', 'dev-list-tests'], cwd=ROOT, text=True, input=query)
    tests = {}
    for line in text.splitlines():
        if line.startswith('TEST '):
            _, name, *sources = line.split()
            tests[name] = set(sources) | {f'tests/{name}.c'}
    if not tests:
        raise ValueError('empty make test manifest')
    return tests


def affected(args):
    if args.limit < 1:
        raise ValueError('--limit must be positive')
    paths = {str((ROOT / p).resolve().relative_to(ROOT)) for p in args.paths}
    if not paths or args.since:
        paths.update(changed(args.since or 'HEAD'))
    if not paths:
        print('没有检测到改动')
        return
    commands = {}
    tests = manifest() if any(p.startswith(('src/', 'tests/')) and p.endswith('.c') for p in paths) else {}
    for p in sorted(paths):
        def suggest(cmd):
            commands.setdefault(cmd, []).append(p)
        if p.endswith('.md'):
            suggest('make check-docs')
            if p == 'docs/debug-dsl.md':
                suggest('make docs-probe')
        if p.endswith('.dsl') and (ROOT / p).is_file():
            suggest('./dev dsl check ' + shlex.quote(p))
            suggest('./dev scene run ' + shlex.quote(p))
        if p in ('dev', 'tests/test_dev.py', 'tests/dev_editor.cjs') or p.startswith('tools/devkit/'):
            suggest('python3 tests/test_dev.py')
        if not p.endswith('.md') and (p.startswith(('tools/survey/', 'tools/probe/', 'tests/test_survey'))
                                      or p in ('tests/test_probe_tool.sh', 'tests/test_terrain_preview.py')):
            suggest('./dev test survey')
        if p in ('scripts/run-scene.sh', 'tests/test_run_scene.py'):
            suggest('python3 tests/test_run_scene.py')
        if p.startswith(('src/core/debug_', 'src/app/game_debug', 'tools/devkit/dsl')):
            suggest('make test-dsl-authority')
            suggest('./dev dsl check')
        if (p == 'Makefile' or p.endswith('.mk') or (p.startswith('src/') and p.endswith('.h'))
                or Path(p).name in {'save_format.c', 'game_save.c', 'cube_address_save.c'}):
            suggest('make test')
        if p.endswith('.c') and p.startswith(('tests/', 'src/')):
            matches = [name for name in tests if p in tests[name]]
            matches.sort(key=lambda t: (t not in (Path(p).stem, 'test_' + Path(p).stem), len(tests[t]), t))
            for name in matches[:args.limit]:
                suggest('make test-one TEST=' + name)
            if len(matches) > args.limit:
                print(f'# {p} 共关联 {len(matches)} 项，可用 --limit 调整')
    for cmd, sources in commands.items():
        print(cmd, ' #', ', '.join(sources))
    for p in sorted(paths.difference(*commands.values())):
        print(f'# {p} 未匹配，请检查是否需要补定向测试')
