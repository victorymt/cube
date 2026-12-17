"""Pinned photo views for the resident debug session."""
import math


STARTUP = """terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
weather force clear 0 36000
hud debug off
fly on
hud visible off
"""

# The original planet-moire views plus local material close-ups. Only
# consecutive captures at one view share the simulation tick.
SCENES = {'ring': 70, 'canyon': 102, 'hall': 80, 'cliff': 76, 'forest': 78}
_ENTRY = {
    'ring': 'surface monument ring 0 -1700 2050 -10800 0 4350 0',
    'canyon': 'surface address 0 75292 130012 146 -1.749 0.12',
    'hall': 'surface monument ring 0 -3130 11 -868 -3110 13 -690',
    'cliff': 'surface address 0 75292 130136 100 -2.72 0.12',
    'forest': 'teleport 310332.5 159 166402.5 0.725232 0.11',
}
_HORIZON = ('final', 'clay', 'shadow')
MODES = _HORIZON + ('albedo', 'normal', 'ao', 'diffuse', 'specular')
NEARBY = {'ring': 'hall', 'canyon': 'cliff'}
SUPPORTED = {scene: _HORIZON if scene in NEARBY else MODES for scene in SCENES}
SHADERS = ('builtin', 'reload')
LIMITS = {'light': (0, 2, 1), 'fog': (0, 2, 0), 'exposure': (-1, 1, 0), 'fov': (5, 120, 70)}


def options(payload: dict) -> dict:
    """Expand every setting before dispatch so one caller cannot inherit another's tuning."""
    if not isinstance(payload, dict) or payload.keys() - {'scene', 'mode', 'shader', *LIMITS}:
        raise ValueError('unknown debug view fields')
    scene, mode = payload.get('scene'), payload.get('mode', 'final')
    if not isinstance(scene, str) or scene not in SCENES:
        raise ValueError('unknown debug view scene')
    if mode not in MODES:
        raise ValueError('unknown debug view mode')
    if mode not in SUPPORTED[scene]:
        raise ValueError(f'{scene} 远景仅支持 final、clay、shadow。查看 {mode} 请改用 {NEARBY[scene]} 或 forest。')
    settings = {'scene': scene, 'mode': mode}
    if 'shader' in payload:
        if payload['shader'] not in SHADERS:
            raise ValueError('unknown debug view shader')
        settings['shader'] = payload['shader']
    for name, (low, high, default) in LIMITS.items():
        value = payload.get(name, SCENES[scene] if name == 'fov' else default)
        if type(value) not in (int, float) or not low <= value <= high:
            raise ValueError(f'{name} must be a number between {low} and {high}')
        settings[name] = value
    return settings


_READY = ('wait until camera.surface_ready && render.coverage.target_missing_sections == 0'
          ' && render.coverage.far_patches > 0 && render.coverage.far_pending == 0'
          ' && render.coverage.live_pending == 0')


def script(settings: dict, previous: str | None) -> str:
    """One complete stdin request. The engine wraps it in a single block."""
    settings = options(settings)
    scene, mode = settings['scene'], settings['mode']
    commands = []
    if scene != previous:
        # photo off is idempotent, including after an interrupted first shot.
        commands.extend(('render debug final', 'photo off',
                         'wait until !camera.returning timeout 7200',
                         _ENTRY[scene], 'weather force clear 0 36000', 'wait frames 2',
                         'wait until stream.surface_ready && !ecology.catchup_pending && weather.cloud_layers == 0'
                         ' && render.cloud_layers == 0 timeout 10500',
                         'world time 0.405', 'photo on'))
        if scene == 'canyon':
            commands.append('photo move 0 0 500')
        if mode not in _HORIZON:
            commands.extend(('wait frames 2', _READY + ' timeout 10500'))
    commands.extend(f'photo {key} {settings[key]:.9g}' for key in LIMITS)
    commands.extend((f'render debug {mode}', 'wait frames 2'))
    # Only final, clay and shadow submit distant tiles.
    commands.append(_READY + ' && render.coverage.landscape_pending == 0 timeout 10500' if mode in _HORIZON else
                    'wait until camera.surface_ready && render.coverage.target_missing_sections == 0 timeout 10500')
    commands.extend(('assert camera.photo && !camera.inside_solid && !camera.hud_visible',
                     'screenshot', 'wait frames 1'))
    return '\n'.join(commands) + '\n'


# Loose world-space anchors reject another scene without turning tiny changes
# in terrain height, lens projection or camera rounding into protocol failures.
_ANCHORS = {
    'ring': ((323378, 3603, 175968), (324201, 3750, 176559)),
    'canyon': ((66664, 2206, 1154), (65663, 2329, 974)),
    'hall': ((336396, 1245, 183620), (337242, 1249, 184198)),
    'cliff': ((67146, 2102, 1096), (66730, 2224, 168)),
    'forest': ((310333, 161, 166403), (311008, 273, 167164)),
}


def verify(settings: dict, report: dict[str, str]) -> None:
    """Reject stale shots and incomplete coverage before publishing a frame."""
    expected = {'world.seed': '1448040515', 'world.dimension': 'home',
                'camera.photo': 'true', 'camera.inside_solid': 'false',
                'weather.phenomenon': 'Clear', 'render.debug_mode': settings['mode']}
    if settings['mode'] in _HORIZON:
        expected['render.coverage.landscape_pending'] = '0'
    for name in ('far_pending', 'live_pending', 'far_missing', 'live_missing',
                 'target_missing_sections', 'live_duplicates', 'monument_missing'):
        expected['render.coverage.' + name] = '0'
    for field, value in expected.items():
        if report.get(field) != value:
            raise RuntimeError(f'unexpected {field} in capture report')
    try:
        if report['capture.simulation_tick'] != report['chunks.simulation_tick']:
            raise RuntimeError('stale simulation tick')
        if settings['mode'] in _HORIZON and int(report['render.coverage.far_patches']) <= 0:
            raise RuntimeError('no distant terrain')
        if not math.isclose(float(report['world.day_time']), .405, abs_tol=1e-6):
            raise RuntimeError('unexpected time of day')
        for key in LIMITS:
            field = 'camera.fov_y_degrees' if key == 'fov' else 'camera.' + key
            if not math.isclose(float(report[field]), settings[key], abs_tol=1e-5):
                raise RuntimeError(f'unexpected {field} in capture report')
        for field, anchor in zip(('camera.position', 'camera.target'), _ANCHORS[settings['scene']]):
            if not math.dist(map(float, report[field].split(',')), anchor) < 4:
                raise RuntimeError(f'unexpected {field} in capture report')
    except (KeyError, ValueError, TypeError, AttributeError) as exc:
        raise RuntimeError(f'malformed capture report ({exc})') from exc
