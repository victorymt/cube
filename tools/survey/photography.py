"""Frame a real, sampled landscape and emit a repeatable Homeworld photo session.

Frame calculations use engine unit vectors, including across cube seams. Sparse
sight lines reject evident occluders. A loaded camera and human review of each
actual screenshot remain necessary for fine terrain, vegetation and structures.
"""
from dataclasses import dataclass
import math
from pathlib import Path
import struct

import sample


class NoViewError(ValueError):
    """No sampled composition met the camera and line-of-sight constraints."""


def _integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'invalid {name}, expected integer {low}..{high}')
    return value


def _number(value, low, high, name):
    if type(value) not in (int, float) or not low <= value <= high:
        raise ValueError(f'invalid {name}, expected number {low}..{high}')
    return float(value)


def _seed(value):
    return _integer(value, 1, 0xffffffff, 'world seed')


def scene_start(seed: int) -> str:
    """The seed is a menu command. Batch only shots from the same world."""
    return f'''terrain varied
world seed {_seed(seed)}
start
wait until game.screen == "playing" timeout 7200
assert world.seed == {seed}
view distance 4
view first
weather damage off
hud debug off
hud visible off
fly on
'''


def scene_shot(candidate: dict) -> str:
    """Observe an actual landscape-shadow submission before freezing the clock."""
    cam = candidate.get('camera')
    if not isinstance(cam, dict) or cam.get('weather') != 'clear':
        raise ValueError('expected a camera with clear weather')
    face = _integer(cam.get('face'), 0, 5, 'face')
    u = _integer(cam.get('u'), 0, sample.FACE_SIZE-1, 'u')
    v = _integer(cam.get('v'), 0, sample.FACE_SIZE-1, 'v')
    altitude = _number(cam.get('altitude'), 0, 32768, 'altitude')
    yaw = _number(cam.get('yaw'), -math.pi, math.pi, 'yaw')
    pitch = _number(cam.get('pitch'), -math.radians(89.5), math.radians(89.5), 'pitch')
    fov = _number(cam.get('fov'), 5, 120, 'vertical field of view')
    phase = _number(cam.get('time'), .33, .67, 'day phase')
    warm = .60 if phase <= .50 else .40
    # A cached shadow map reports zero draws. Shift daylight only after all
    # patches are ready so the forced refresh includes the final terrain.
    return f'''weather force clear 0 36000
world time {warm:.2f}
surface address {face} {u} {v} {altitude:.6f} {yaw:.10f} {pitch:.10f}
wait frames 24
wait until !ecology.catchup_pending && stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 7200
world time {phase:.6f}
wait until render.coverage.landscape_shadows > 0 && render.coverage.landscape_triangles > 0 timeout 240
photo on
photo look {yaw:.10f} {pitch:.10f}
photo fov {fov:.4f}
wait frames 20
wait until camera.surface_ready && stream.surface_ready && stream.cube.visual_ready && render.coverage.far_patches > 0 && render.coverage.far_published > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.landscape_pending == 0 && render.coverage.target_missing_sections == 0 && render.coverage.main_target_lod_missing_sections == 0 && render.coverage.shadow_target_lod_missing_sections == 0 timeout 7200
assert !camera.inside_solid && camera.photo && !camera.hud_visible
assert camera.fov > {fov-.01:.4f} && camera.fov < {fov+.01:.4f}
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.live_duplicates == 0 && render.coverage.monument_missing == 0
assert render.coverage.far_draws > 0 || render.coverage.main_drawn_sections > 0
screenshot
wait frames 3
photo off
wait until !camera.returning && stream.surface_ready timeout 5400
'''


def scene_end() -> str:
    return 'exit 0\n'


def scene_text(candidates: list[dict]) -> str:
    if not candidates:
        raise ValueError('empty photography session')
    seed = _seed(candidates[0].get('seed'))
    if any(_seed(c.get('seed')) != seed for c in candidates):
        raise ValueError('cannot photograph different worlds in one session')
    return scene_start(seed) + ''.join(map(scene_shot, candidates)) + scene_end()


def write_scene(path: Path, candidate: dict) -> None:
    path.write_text(scene_text([candidate]), encoding='utf-8')


def _float32(value):
    return struct.unpack('f', struct.pack('f', value))[0]


# SurfaceMapPointFromVector uses the double radius. Physical elevations are
# relative to the float SURFACE_RADIUS_BLOCKS, even in double positions.
_MAP_RADIUS = 4 * sample.FACE_SIZE / math.tau
_RADIUS = _float32(_MAP_RADIUS)
_EYE_HEIGHT = 1.55


def _dot(a, b):
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]


@dataclass(frozen=True)
class _Point:
    i: int
    j: int
    up: tuple
    elevation: float
    surface: float
    water: bool
    rocks: tuple
    row: dict

    def address(self):
        return {k: int(self.row[k]) for k in ('face', 'u', 'v', 'du', 'dv')}

    def clearance(self, height):
        distance = height - self.surface
        for low, high in self.rocks:
            distance = min(distance, max(low - height, height - high))
        return distance


def _point(row, step):
    xyz = tuple(float(row[key]) for key in 'xyz')
    radius = math.hypot(*xyz)
    if abs(radius - (_RADIUS + .5)) > .01:
        raise ValueError('expected a SurfaceCellCenter at radial zero')
    up = tuple(x / radius for x in xyz)
    elevation = float(row['elevation'])
    # TerrainCubeBlock rounds the bed with lroundf. A filled voxel at h
    # ends at h+1. This differs from floor(elevation + altitude) for the
    # player anchor, which must keep the sampled elevation unrounded.
    h = _float32(elevation)
    surface = 1 + (math.floor(h+.5) if h >= 0 else math.ceil(h-.5))
    ocean = int(row['ocean_depth']) > 0
    wet = row['surface_water'] == '1' or ocean
    if ocean:
        surface = max(surface, math.floor(_float32(float(row['sea_level']))) + 1)
    if row['surface_water'] == '1':
        surface = max(surface, math.floor(_float32(float(row['water_level']))) + 1)
    rocks = []
    for part in row['layers'].split('|') if row['layers'] else ():
        kind, lo, water, hi = part.split(':')
        lo, water, hi = int(lo), int(water), int(hi)
        if not lo < hi or not lo <= water <= hi or kind not in ('C', 'R'):
            raise ValueError(f'invalid sampled layer {part}')
        if kind == 'R':
            if water != lo:
                raise ValueError(f'invalid detached rock {part}')
            rocks.append((lo, hi))
    return _Point(int(row['du'])//step, int(row['dv'])//step, up, elevation,
                  surface, wet, tuple(sorted(rocks)), row)


def _subjects(points, category, radius):
    """Pick separate high-scoring regions so one blocked peak never wins by default."""
    bottom = min(p.surface for p in points.values())
    relief = max(1, max(p.surface for p in points.values()) - bottom)
    regions = {}
    for p in points.values():
        distance = math.hypot(p.i, p.j) / radius
        height = (p.surface - bottom) / relief
        slope = math.atan(float(p.row['grade'])) / (math.pi / 2)
        aim = p.surface + 3
        neighbours = [points[q] for q in ((p.i-1,p.j), (p.i+1,p.j),
                                          (p.i,p.j-1), (p.i,p.j+1)) if q in points]
        if category == 'island':
            if not p.rocks:
                continue
            lo, hi = p.rocks[-1]
            # Choose an exposed wall. Over a continuous shelf use its crest.
            rim = any(not n.rocks for n in neighbours)
            aim = (lo + hi)/2 if rim else hi + 3
            score = .8*rim + .2*min(1, (hi-lo)/650)
        elif category in ('lake', 'coast'):
            if category == 'lake' and not (p.row['water_level'] and p.row['landform'] == 'lake'):
                continue
            if category == 'coast' and not int(p.row['ocean_depth']):
                continue
            shore = any(not n.water for n in neighbours)
            score = .7*shore + .2 + .1*slope
        elif category == 'gorge':
            score = .6*(1-height) + .3*slope + .1*p.water
        elif category == 'karst':
            if 'C:' not in p.row['layers']:
                continue
            score = .5 + .25*bool(int(p.row['shaft_mask'])) + .25*slope
        elif category == 'ice':
            if not int(p.row['ice_depth']):
                continue
            score = .65 + .35*height
        elif category == 'mountain':
            score = .85*height + .15*slope
        elif category == 'plain':
            score = .5 + .25*slope
        else:
            raise ValueError(f'unknown survey category {category}')
        score -= .24*distance
        region = (round(p.i/radius), round(p.j/radius))
        if region not in regions or score > regions[region][0]:
            regions[region] = (score, p, aim)
    return sorted(regions.values(), key=lambda item: -item[0])[:6]


def _views(points, radius):
    """A fixed-size pool of actual survey points with oblique and axial views."""
    for k in sorted({-radius, -(radius//2), 0, radius//2, radius}):
        yield points[k, -radius]
        yield points[k, radius]
        if abs(k) != radius:
            yield points[-radius, k]
            yield points[radius, k]


def _path(points, eye, subject, cosine, sine):
    """Project sampled columns onto the radial plane containing the sight line.

    A straight segment between two points above a sphere sags relative to
    local ground. Return radial intersection weights for each actual column
    direction, shared by all proposed eye heights along this bearing.
    """
    di, dj = subject.i - eye.i, subject.j - eye.j
    steps = max(abs(di), abs(dj))
    tangent = tuple((b - cosine*a) / sine for a, b in zip(eye.up, subject.up))
    span = math.atan2(sine, cosine)
    path = []
    for index in range(1, steps):
        i, j = eye.i + di*index/steps, eye.j + dj*index/steps
        # Near a cell boundary test both neighbours. The major axis is
        # integral, so each cross-section visits at most two columns.
        for x in range(math.ceil(i-.65), math.floor(i+.65)+1):
            for y in range(math.ceil(j-.65), math.floor(j+.65)+1):
                p = points[x, y]
                along = math.atan2(_dot(p.up, tangent), _dot(p.up, eye.up))
                if 0 < along < span:
                    path.append((p, math.sin(span-along)/sine, math.sin(along)/sine))
    return path


def _clearance(path, height, aim):
    if not path:
        return None
    clearance = math.inf
    for p, a, b in path:
        radial = 1/(a/(_RADIUS+height) + b/(_RADIUS+aim)) - _RADIUS
        clearance = min(clearance, p.clearance(radial))
        if clearance <= 0:
            break
    return clearance


def _orientation(eye):
    x, y, z = eye.up
    longitude, latitude = math.atan2(z, x), math.atan2(y, math.hypot(x, z))
    east = (-math.sin(longitude), 0, math.cos(longitude))
    north = (-math.sin(latitude)*math.cos(longitude), math.cos(latitude),
             -math.sin(latitude)*math.sin(longitude))
    return longitude, latitude, east, north


def _framing(eye, subject, height, aim, points, radius, category):
    """Measure vertical angular spread around the subject in the camera frame."""
    lon, lat, east, north = _orientation(eye)
    yaw = math.atan2(_dot(subject.up, east), _dot(subject.up, north))
    forward = tuple(math.sin(yaw)*e + math.cos(yaw)*n for e, n in zip(east, north))

    def angle(p, h):
        return math.atan2((_RADIUS+h)*_dot(p.up, eye.up) - (_RADIUS+height),
                          (_RADIUS+h)*_dot(p.up, forward))

    center = angle(subject, aim)
    angles = [center]
    delta = max(1, radius//5)
    for i in range(-2, 3):
        for j in range(-2, 3):
            p = points.get((subject.i + i*delta, subject.j + j*delta))
            if not p or _dot(p.up, forward) <= 0:
                continue
            if category == 'island' and p.rocks:
                angles.extend(angle(p, h) for h in p.rocks[-1])
            else:
                angles.append(angle(p, p.surface))
    angles.sort()
    # Avoid making a single extreme foreground column dictate the whole lens.
    trim = len(angles)//10
    lower, upper = angles[trim], angles[-trim-1]
    fov = round(max(38., min(78., math.degrees(upper-lower)*1.45 + 16)), 2)
    shift = math.radians(.12*fov)
    pitch = center + max(-shift, min(shift, (lower+upper)/2 - center))
    position = [_float32(lon*_MAP_RADIUS), _float32(height), _float32(lat*_MAP_RADIUS)]
    target = [_float32(pos + 1024*d) for pos, d in zip(position, (
        math.sin(yaw)*math.cos(pitch), math.sin(pitch), math.cos(yaw)*math.cos(pitch)))]
    return {'yaw': yaw, 'pitch': pitch, 'fov': fov, 'position': position, 'target': target}


def plan_camera(candidate: dict, grid: list[dict]) -> dict:
    """Plan one camera on a verified fine grid. All offsets are face cells."""
    try:
        radius, step = candidate['radius'], candidate['step']
        sample.validate_grid(grid, _seed(candidate['seed']), candidate['face'],
                             candidate['u'], candidate['v'], radius, step)
        points = {(p.i, p.j): p for p in (_point(row, step) for row in grid)}
        category = candidate['category']
    except (KeyError, TypeError, OverflowError) as error:
        raise ValueError('invalid camera candidate or survey grid') from error
    wanted = {'island': .04, 'mountain': -.04, 'ice': -.10, 'gorge': -.37}.get(category, -.26)
    best = None
    for priority, subject, aim in _subjects(points, category, radius):
        for eye in _views(points, radius):
            cosine = _dot(eye.up, subject.up)
            sine = math.hypot(*(b-cosine*a for a, b in zip(eye.up, subject.up)))
            distance = _RADIUS*math.atan2(sine, cosine)
            if distance < max(5, .32*radius*step):
                continue
            path = _path(points, eye, subject, cosine, sine)
            # Try an eye just above the local canopy and several oblique views.
            minimum = eye.surface + 24
            for proposed in (minimum, aim-distance*wanted, aim+distance*.25, aim+distance*.55):
                radial = math.ceil(max(minimum, proposed))
                height = radial + _EYE_HEIGHT
                if height >= 16384 or eye.clearance(height) < 18:
                    continue
                pitch = math.atan2((_RADIUS+aim)*cosine - (_RADIUS+height), (_RADIUS+aim)*sine)
                if abs(pitch) > math.radians(73):
                    continue
                clearance = _clearance(path, height, aim)
                if clearance is not None and clearance < min(12, max(1, .06*step)):
                    continue
                score = (priority - .7*abs(pitch - wanted)
                         + .18*min(1, distance/(radius*step))
                         + .12*min(1, (clearance or 0)/max(15, step*.5)))
                if best is None or score > best[0]:
                    best = score, eye, subject, aim, radial, distance, len(path), clearance
    if best is None:
        raise NoViewError('no unobstructed sampled sight line within camera limits')
    score, eye, subject, aim, radial, distance, count, clearance = best
    lens = _framing(eye, subject, radial + _EYE_HEIGHT, aim, points, radius, category)
    # Keep the DSL argument a quarter cell away from integer boundaries when
    # a measured CSV elevation is parsed back into the engine's float field.
    altitude = round(radial + .25 - eye.elevation, 6)
    return {**eye.address(), **lens, 'altitude': altitude, 'elevation': eye.elevation,
            'weather': 'clear', 'time': .405 if math.sin(lens['yaw']) < 0 else .595,
            'target_du': int(subject.row['du']), 'target_dv': int(subject.row['dv']),
            'aim': {**subject.address(), 'elevation': subject.elevation, 'radial': aim},
            'arc_m': round(distance, 3), 'ray_samples': count,
            'min_clearance_m': None if clearance is None else round(clearance, 3),
            'score': round(score, 6)}
