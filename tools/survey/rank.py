"""Rank measured terrain. No generated heights, camera tests or rendered pixels here."""
from collections import Counter, defaultdict
import math


def _unit(value):
    return max(0.0, min(1.0, value))


def _surface(row):
    # Do not score the depth of a submerged basin as a visible cliff.
    if int(row['ocean_depth']):
        sea = float(row['sea_level'])
        return max(sea, float(row['water_level'])) if row['water_level'] else sea
    if row['water_level']:
        return float(row['water_level'])
    return float(row['elevation'])


def _opposite_depth(surface, index, side, distance):
    """Highest pair of opposing walls with a lower route along the other axis."""
    u, v = index % side, index // side
    if min(u, v, side-1-u, side-1-v) < distance:
        return 0.0
    floor = surface[index]
    east, north = (min(surface[index-d], surface[index+d]) - floor
                   for d in (distance, distance*side))
    return max(0.0, max(east, north) - max(0.0, min(east, north)))


def _identity(row):
    seed, face, u, v = (int(row[k]) for k in ('seed', 'face', 'u', 'v'))
    return dict(id=f's{seed}-f{face}-u{u}-v{v}', seed=seed, face=face, u=u, v=v)


def prospects(grid):
    """Return a small beam per measured theme, including rare underground strata."""
    side = math.isqrt(len(grid))
    z = [_surface(row) for row in grid]
    groups = defaultdict(list)
    for i, row in enumerate(grid):
        if int(row['ocean_depth']):
            continue
        adjacent = [grid[j] for j in (i-1, i+1, i-side, i+side) if 0 <= j < len(grid)
                    and (abs(i-j) == side or i//side == j//side)]
        height = z[i] - float(row['sea_level'])
        drop = max(z[i] - _surface(cell) for cell in adjacent)
        cut = _opposite_depth(z, i, side, 1)
        if 'R' in row['layers']:
            category, feature = 'island', 1.0
        elif 'C' in row['layers']:
            category, feature = 'karst', 1.0
        elif int(row['ice_depth']):
            category, feature = 'ice', _unit(int(row['ice_depth'])/250)
        elif row['landform'] == 'lake' and row['water_level']:
            category, feature = 'lake', 0.9
        elif height < 350 and any(int(r['ocean_depth']) for r in adjacent):
            category, feature = 'coast', 0.8
        elif cut > 600:
            category, feature = 'gorge', _unit(cut/2500)
        else:
            category, feature = 'mountain', _unit(height/6000)
        score = (36*feature + 24*_unit(height/5500) + 22*_unit(max(drop, cut)/3500)
                 + 18*_unit(float(row['slope'])/0.8))
        # A large grid can contribute tens of thousands of similar peaks.
        # Retain the same deterministic top four without allocating all of them.
        group = groups[category]
        score = round(score, 3)
        if len(group) == 4 and score < group[-1]['score']:
            continue
        group.append(dict(_identity(row), category=category, score=score,
                          xyz=tuple(float(row[k]) for k in 'xyz'),
                          du=int(row['du']), dv=int(row['dv'])))
        group.sort(key=lambda r: (-r['score'], r['id']))
        del group[4:]
    return [row for group in groups.values() for row in group]


def choose(items, selected, *, coarse=False):
    """Return one priority winner without consuming a slot for a rejected camera."""
    counts = {key: Counter(row[key] for row in selected) for key in ('category', 'seed', 'face')}

    def priority(item):
        seen = counts['category'][item['category']]
        merit = item['score']
        # A coarse measurement is a hint. Try each theme at least once before
        # preferring a second high peak over the first coast or narrow gorge.
        if coarse:
            merit /= math.sqrt(1 + seen)
        else:
            merit += 34/(1 + seen)
        merit += 12/(1 + counts['seed'][item['seed']]) + 6/(1 + counts['face'][item['face']])
        return (coarse and seen > 0, -merit, -item['score'], item['id'])

    return min(items, key=priority)


def shortlist(proposals, count, separation):
    """Cross-face exclusion by engine chord distance, independent for each seed."""
    selected = []
    while proposals and len(selected) < count:
        winner = choose(proposals, selected, coarse=True)
        selected.append(winner)
        proposals = [r for r in proposals if r['seed'] != winner['seed'] or
                     math.dist(r['xyz'], winner['xyz']) >= separation]
    return selected


def describe(grid):
    """Measurements over one complete fine grid. Fractions count samples, not area."""
    size = len(grid)
    side = math.isqrt(size)
    heights = [float(row['elevation']) for row in grid]
    surface = [_surface(row) for row in grid]
    visible = sorted(surface)
    wet = [bool(int(row['ocean_depth']) or row['water_level']) for row in grid]
    grades = sorted(float(row['grade']) for row, covered in zip(grid, wet) if not covered)
    grade = grades[math.ceil(.9*len(grades))-1] if grades else 0.0
    water = sum(wet)/size
    ocean = sum(bool(int(row['ocean_depth'])) for row in grid)/size
    lake = sum(bool(row['water_level']) and row['landform'] == 'lake' for row in grid)/size
    ice = sum(int(row['ice_depth']) > 0 for row in grid)/size
    gallery = sum('C' in row['layers'] for row in grid)/size
    island = sum('R' in row['layers'] for row in grid)/size
    wall = max(_opposite_depth(surface, i, side, max(1, side//5)) for i in range(size))
    spread = visible[int(.90*(size-1))] - visible[int(.10*(size-1))]
    exposure = visible[-1] - visible[0]
    if island:
        category, feature = 'island', _unit(island/.08)
    elif gallery:
        category, feature = 'karst', _unit(gallery/.08)
    elif .015 <= ocean and water < 1:
        category, feature = 'coast', _unit(4*min(ocean, 1-water))
    elif lake >= .02 and water < 1:
        category, feature = 'lake', _unit(5*min(lake, 1-water))
    elif ice >= .015:
        category, feature = 'ice', _unit(ice/.25)
    elif wall >= max(350, exposure*.36):
        category, feature = 'gorge', _unit(wall/1500)
    elif exposure >= 250:
        category, feature = 'mountain', _unit(exposure/3000)
    else:
        category, feature = 'plain', 0.0
    parts = dict(exposure=40*_unit(exposure/4000), spread=20*_unit(spread/2500),
                 grade=12*_unit(grade/1.5), wall=8*_unit(wall/1500), feature=20*feature)
    points = {key: round(value, 3) for key, value in parts.items()}
    metrics = dict(min_elevation=min(heights), max_elevation=max(heights),
                   relief=max(heights)-min(heights), visible_relief=exposure,
                   visible_spread=spread, wall_depth=wall, grade_p90=grade,
                   water_fraction=water, ocean_fraction=ocean, lake_fraction=lake,
                   ice_fraction=ice, gallery_fraction=gallery, island_fraction=island)
    return dict(_identity(grid[size//2]), category=category, metrics=metrics,
                points=points, score=round(sum(points.values()), 3))
