#!/usr/bin/env python3
"""Verify the hidden session contract in docs/debug-dsl.md on a real GPU.
Check the whole Wayland client lifetime, DSL, screenshot and query results.
Performance budgets belong to the separate three-process comparison.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import shutil
import tempfile

from validate_png import validate

repo = Path(__file__).resolve().parents[1]
binary = Path(sys.argv[1]).resolve()
root = Path(tempfile.mkdtemp(prefix='voxelcraft-hidden-'))
print(f'Hidden window artifacts: {root}', flush=True)


def run(name, *args, source='', expected=0, timeout=False, broken_display=False):
    work = root / name
    work.mkdir()
    (work / 'assets').symlink_to(repo / 'assets')
    env = dict(os.environ, WAYLAND_DEBUG='client')
    if broken_display:
        env['WAYLAND_DISPLAY'] = str(work / 'nonexistent-socket')
    cmd = [binary, '--debug-resolution', '640x480', *args]
    log = work / 'game.log'
    with log.open('wb') as out:
        with subprocess.Popen(cmd, cwd=work, env=env, stdin=subprocess.PIPE,
                              stdout=out, stderr=subprocess.STDOUT) as proc:
            try:
                proc.communicate(source.encode(), timeout=3 if timeout else 120)
                assert not timeout, 'long wait unexpectedly ended'
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=10)
                if not timeout:
                    raise
            assert proc.returncode == expected, (log, proc.returncode)
            assert not Path(f'/proc/{proc.pid}').exists(), proc.pid
    text = log.read_text(errors='replace')
    if broken_display:
        assert 'Failed to create a hidden raylib window' in text, log
        assert 'DEBUG_CONTROL ready' not in text, log
        return
    assert 'GAME_WINDOW mode=hidden backend=wayland framebuffer=640x480 renderer=' in text, log
    assert not re.search(r'renderer=.*(llvmpipe|softpipe|swrast|software rasterizer)', text, re.I), log
    # Require real protocol evidence so an unavailable trace cannot pass by silence.
    assert '.create_surface(' in text, log
    forbidden = re.search(r'\.(get_xdg_surface|get_toplevel|get_layer_surface|attach|activate|'
                          r'set_cursor|set_shape|lock_pointer|confine_pointer|warp_pointer|'
                          r'get_relative_pointer|set_selection)\(|wl_(pointer|keyboard)[#@]\d+\.enter\(', text)
    assert not forbidden, (log, forbidden.group())
    assert 'setting the cursor position' not in text, log
    if not timeout:
        assert re.search(r'wl_surface[#@]\d+\.destroy\(', text), log
    return work


scene = root / 'check.dsl'
scene.write_text('''assert render.window_isolated && render.vsync
start
wait until game.screen == "playing" timeout 1800
pause on
assert render.window_isolated
pause off
wait until stream.cube.local_terrain_ready && render.coverage.main_drawn_sections > 0 timeout 1800
let until_frame = debug.frame + 10
wait until debug.frame >= until_frame timeout 60
assert render.window_isolated
screenshot
''')
work = run('file', '--debug-script', scene)
image, = (work / 'screenshots').glob('*.png')
validate(image, 640, 480)
assert 'coverage.cube.local_terrain_ready=true' in image.with_suffix('.txt').read_text()
run('stdin', '--debug-stdin', source='assert render.window_isolated\nexit 7\n', expected=7)
run('eof', '--debug-hidden', '--debug-stdin', source='assert render.window_isolated\n')
run('broken-block', '--debug-stdin', source='repeat 2 {\n', expected=3)
run('demand-eof', '--debug-stdin', '--debug-on-demand', source='assert debug.frame == 1')
run('demand-broken', '--debug-stdin', '--debug-on-demand', source='repeat 2 {\n', expected=3)
run('no-display', '--debug-stdin', broken_display=True, expected=1)
scene.write_text('assert false\n')
run('failure', '--debug-script', scene, expected=3)
scene.write_text('wait until false timeout 3600\nexit 0\n')
run('timeout', '--debug-script', scene, timeout=True, expected=-9)
# The runner owns the timeout process. Track the exec'ed game by PID to catch
# a wrapper that exits while leaving its child in the desktop session.
wrapper = root / 'launch'
wrapper.write_text('#!/bin/sh\necho $$ > game.pid\nexec "$TEST_GAME" "$@"\n')
wrapper.chmod(0o700)
artifacts = root / 'runner'
result = subprocess.run([repo / 'scripts/run-scene.sh', '--binary', wrapper,
                         '--scene-file', scene, '--run-dir', artifacts, '--timeout', '3'],
                        env=dict(os.environ, TEST_GAME=str(binary)), timeout=25,
                        capture_output=True, text=True)
assert result.returncode == 1, result.stderr
manifest = (artifacts / 'manifest.txt').read_text().splitlines()
assert {'window_mode=hidden', 'status=124', 'ok=false'} <= set(manifest), manifest
assert 'GAME_WINDOW mode=hidden' in (artifacts / 'game.log').read_text()
assert not Path('/proc', (artifacts / 'game.pid').read_text().strip()).exists()
work = run('perf', '--perf', '--perf-report', 'route.keyvalue')
report = dict(line.split('=', 1) for line in (work / 'route.keyvalue').read_text().splitlines())
assert report['window_mode'] == 'hidden' and report['report_status'] == 'pass'
assert report['sample_frames'] == report['gpu_samples'] == '600'
assert float(report['gpu_frame_p95_ms']) > 0 and int(report['instrumented_draw_calls']) > 0
if os.environ.get('E2E_KEEP_ARTIFACTS') != '1':
    shutil.rmtree(root)
print('Hidden sessions passed: Wayland isolation, screenshot, input, exit and GPU timers')
