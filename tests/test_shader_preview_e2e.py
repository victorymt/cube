"""Run after make. Exercise raw shader commands in one hidden GPU process."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'devkit'))
import view_scenes


def exercise(run, game, log):
    def block(dsl='', reason=None):
        source = 'stdin' if dsl else 'start.dsl'
        if dsl:
            game.stdin.write('repeat 1 {\n' + dsl.rstrip() + '\n}\n')
            game.stdin.flush()
        replies = []
        for line in game.stdout:
            log.write(line)
            line = line.rstrip()
            if line.startswith(('DEBUG_CONTROL render shader ', 'DEBUG_CONTROL capture ')):
                replies.append(line)
            if line.startswith('DEBUG_SCRIPT error '):
                assert reason and line.startswith('DEBUG_SCRIPT error source=stdin '), line
                assert line.endswith('code=callback message=debug command failed: ' + reason), line
                return replies
            if line == 'DEBUG_SCRIPT complete source=' + source:
                assert reason is None, (dsl, replies)
                return replies
        raise AssertionError('unexpected EOF')

    revision, active = 0, 'builtin'

    def shader(action, reason=None):
        nonlocal revision, active
        replies = block('render shader ' + action, reason)
        if not reason and action == 'reload':
            revision += 1
            active = 'preview'
        elif not reason and action == 'builtin':
            active = 'builtin'
        expected = 'DEBUG_CONTROL render shader ' + ('error' if reason else 'ok')
        expected += f' action={action} active={active} revision={revision}'
        assert replies == [expected + (' reason=' + reason if reason else '')], replies

    poses = {}

    def capture(label, scene='canyon', dsl='wait frames 2\nscreenshot\nwait frames 1'):
        reply, = block(dsl)
        match = re.fullmatch(r'DEBUG_CONTROL capture ok png=(screenshots/[\w-]+)\.png report=\1\.txt', reply)
        assert match, reply
        path = run / match[1]
        (run / (label + '.png')).symlink_to(match[1] + '.png')
        fields = dict(line.split('=', 1) for line in path.with_suffix('.txt').read_text().splitlines()
                      if '=' in line)
        pose = tuple(fields[k] for k in ('camera.position', 'camera.target', 'capture.simulation_tick',
                                         'capture.world_generation'))
        assert fields['camera.photo'] == 'true' and poses.setdefault(scene, pose) == pose, pose
        if scene == 'canyon':
            view_scenes.verify(settings, fields)
        print(label, pose, flush=True)
        with Image.open(path.with_suffix('.png')) as image:
            return image.convert('RGB')

    block()
    world, water = run / 'world.frag', run / 'water.frag'
    water.write_text('keep')
    shader('export', 'shader_export_water')
    assert not world.exists() and water.read_text() == 'keep'
    water.unlink()
    shader('export')
    original, lake = world.read_bytes(), water.read_bytes()
    shader('export', 'shader_export_world')
    assert world.read_bytes() == original and water.read_bytes() == lake
    settings = view_scenes.options({'scene': 'canyon'})
    capture('warmup', dsl=view_scenes.script(settings, None))
    before = capture('baseline')
    shader('reload')
    unchanged = capture('unchanged')
    # Inject a strong tint after shading without optimizing away any uniforms.
    world.write_bytes(original[:original.rindex(b'}')] + b'finalColor.rgb *= vec3(1,.1,.1);\n}\n')
    shader('reload')
    changed = capture('surface')
    world.unlink()
    shader('reload', 'shader_read_world')
    world.symlink_to(water)
    shader('reload', 'shader_read_world')
    world.unlink()
    os.mkfifo(world)
    shader('reload', 'shader_read_world')
    world.unlink()
    for contents in (b'', original + b'\0', b'a' * (256 * 1024 + 1)):
        world.write_bytes(contents)
        shader('reload', 'shader_read_world')
    for contents, reason in (
            (original.replace(b'#version 330', b'#version 450'), 'shader_version'),
            (original + b'\n#error broken\n', 'shader_world'),
            (original + b'\n#ifdef MONUMENT\n#error broken\n#endif\n', 'shader_monument'),
            (original.replace(b'in vec2 fragLighting;', b'in vec3 fragLighting;'), 'shader_world'),
            (original.replace(b'cameraPosition', b'unboundCamera'), 'shader_world')):
        assert contents != original
        world.write_bytes(contents)
        shader('reload', reason)
    world.write_bytes(original)
    water.unlink()
    shader('reload', 'shader_read_water')
    water.write_bytes(lake + b'\n#error broken\n')
    shader('reload', 'shader_water')
    retained = capture('retained')
    shader('builtin')
    shader('builtin')
    restored = capture('restored')

    # Use the established cave-lake view to isolate the transparent pass.
    water_scene = (ROOT / 'docs/visual/planet-water-coverage.dsl').read_text()
    setup = water_scene[water_scene.index('surface address'):water_scene.index('repeat 4')]
    dry = capture('water-baseline', 'lake', 'photo off\nwait until !camera.returning timeout 7200\n'
                  + setup + 'screenshot\nwait frames 1')
    water.write_bytes(lake.replace(b'void main()', b'void shade()') +
                      b'\nvoid main(){ shade(); finalColor.rgb *= vec3(.1,1,.1); }\n')
    shader('reload')
    wet = capture('water-edited', 'lake')
    # Leave the preview active to exercise shutdown with both sets allocated.

    def delta(left, right):
        return sum(ImageStat.Stat(ImageChops.difference(left, right)).mean) / 3

    effect, water_effect = delta(before, changed), delta(dry, wet)
    errors = delta(before, unchanged), delta(changed, retained), delta(before, restored)
    print(f'PID {game.pid}, surface {effect:.4f}, water {water_effect:.4f}, control deltas {errors}')
    assert effect > 5 and water_effect > 1 and max(errors) < effect / 8


def main():
    run = Path(tempfile.mkdtemp(prefix='shader-preview-', dir=ROOT / 'build'))
    print(run, flush=True)
    (run / 'assets').symlink_to(ROOT / 'assets', target_is_directory=True)
    (run / 'start.dsl').write_text(view_scenes.STARTUP)
    args = [ROOT / 'build/normal/voxelcraft', '--debug-resolution', '1280x720',
            '--debug-script', 'start.dsl', '--debug-stdin', '--debug-on-demand']
    with (run / 'game.log').open('w', buffering=1) as log, subprocess.Popen(
            args, cwd=run, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, errors='replace') as game:
        try:
            exercise(run, game, log)
            tail, _ = game.communicate(timeout=30)
            log.write(tail)
            assert game.returncode == 0, game.returncode
        finally:
            if game.poll() is None:
                game.kill()


if __name__ == '__main__':
    main()
