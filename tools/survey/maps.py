"""Static survey plates, in face-grid units horizontally and radial metres vertically."""
import csv
import hashlib
import io
from itertools import groupby, zip_longest
import math
from pathlib import Path
import sys
from xml.sax.saxutils import escape, quoteattr

from sample import validate_grid

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'probe'))
from terrain_preview import png, ramp, spans
sys.path.pop(0)


PAPER, INK, MUTED, ORANGE = '#f5f2e9', '#16353a', '#456269', '#c65124'
LAND = ('225756', '66917d', 'b9bb87', 'ddbf84', 'c98c63', 'f7e7cb')
LAYER = {'R': ('实体', '#996743'), 'A': ('空气', '#c6dedd'), 'W': ('水', '#167eb0'),
         'I': ('冰', '#88ebff'), 'L': ('熔岩', '#d44516')}


def _metres(value):
    return f'{value / 1000:.2f} km' if value >= 1000 else f'{value:.1f} m'


class _Plate:
    """Both images expose the sample-centre coordinates for the offline book cursor."""
    def __init__(self, width, height, title, kind, site, digest, transect):
        camera = site['camera']
        info = {'kind': kind, 'site': site['id'], 'grid-sha256': digest,
                'camera-du': camera['du'], 'camera-dv': camera['dv'],
                'transect': ' '.join(f'{n:.4f}' for n in transect)}
        info.update((key, site[key]) for key in ('seed', 'face', 'u', 'v'))
        attrs = ' '.join(f'data-{k}={quoteattr(str(v))}' for k, v in info.items())
        self.parts = [
            '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
            f'width="{width}" height="{height}" viewBox="0 0 {width} {height}" {attrs} '
            'font-family="Noto Sans CJK SC,Microsoft YaHei,sans-serif">',
            f'<title>{title} · {escape(str(site["id"]))}</title>']
        self.rect(0, 0, width, height, PAPER)
        self.rect(44, 35, 6, 31, ORANGE)
        self.text(67, 63, title, 32, bold=True)
        self.text(width-46, 61, f'种子 {site["seed"]}   ·   面 {site["face"]}    '
                  f'U {site["u"]}    V {site["v"]}', 21, MUTED, 'end')
        self.rect(44, 90, width-88, 1, '#95a5a1')

    def text(self, x, y, text, size=20, fill=INK, anchor='start', bold=False):
        self.parts.append(f'<text x="{x:.2f}" y="{y:.2f}" fill="{fill}" font-size="{size}" '
                          f'font-weight="{700 if bold else 400}" text-anchor="{anchor}">'
                          f'{escape(str(text))}</text>')

    def rect(self, x, y, w, h, fill):
        self.parts.append(f'<rect x="{x:.3f}" y="{y:.3f}" width="{w:.3f}" height="{h:.3f}" '
                          f'fill="{fill}"/>')

    def path(self, geometry, color=INK, width=2, extra=''):
        self.parts.append(f'<path d="{geometry}" fill="none" stroke="{color}" '
                          f'stroke-width="{width}" {extra}/>')

    def svg(self):
        return '\n'.join(self.parts) + '\n</svg>\n'


def _contours(heights, side, spacing, x, y, levels):
    """Linear intersections of sampled edges. Resolve saddle cases at the cell mean."""
    for v in range(side-1):
        for u in range(side-1):
            i = u + v*side
            corners = [heights[j] for j in (i, i+1, i+side+1, i+side)]
            low, high = min(corners), max(corners)
            for level in levels:
                if not low < level <= high:
                    continue
                hits = []
                for edge, a in enumerate(corners):
                    b = corners[(edge+1) % 4]
                    if (a < level) != (b < level):
                        t = (level-a)/(b-a)
                        du, dv = ((t, 0), (1, t), (1-t, 1), (0, 1-t))[edge]
                        hits.append(f'{x+(u+du)*spacing:.1f},{y+(v+dv)*spacing:.1f}')
                if len(hits) == 4 and (sum(corners)/4 < level) != (corners[0] < level):
                    hits.append(hits.pop(0))
                for start, end in zip(hits[::2], hits[1::2]):
                    yield f'M{start}L{end}'


def _camera(plate, camera, positions):
    def locate(prefix):
        try:
            return positions[camera[prefix+'du'], camera[prefix+'dv']]
        except KeyError as error:
            raise ValueError('camera or target outside the sampled grid') from error

    x, y = locate('')
    if 'target_du' in camera or 'target_dv' in camera:
        tx, ty = locate('target_')
        dx, dy = tx-x, ty-y
        length = math.hypot(dx, dy)
        if length:
            a, b = dx/length, dy/length
            line = (f'M{x:.2f},{y:.2f}L{tx:.2f},{ty:.2f}'
                    f'm{-15*a-8*b:.2f},{-15*b+8*a:.2f}L{tx:.2f},{ty:.2f}'
                    f'l{-15*a+8*b:.2f},{-15*b-8*a:.2f}')
            plate.path(line, PAPER, 9)
            plate.path(line, ORANGE, 4)
    plate.parts.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="10" '
                       f'fill="{ORANGE}" stroke="{PAPER}" stroke-width="4"/>')


def _mask(plate, mask, side, left, top, spacing, color, outline=False):
    """Union of sampling footprints, avoiding dotted screens on dense grids."""
    cells, edges = [], []
    for v in range(side):
        u = 0
        for selected, group in groupby(mask[v*side:(v+1)*side]):
            count = len(list(group))
            if selected:
                x, y = left+u*spacing, top+v*spacing
                cells.append(f'M{x:.2f},{y:.2f}h{count*spacing:.2f}v{spacing:.2f}H{x:.2f}z')
                if outline:
                    for end in (x, x+count*spacing):
                        edges.append(f'M{end:.2f},{y:.2f}v{spacing:.2f}')
                    for i in range(u, u+count):
                        for dv in (-1, 1):
                            if not 0 <= v+dv < side or not mask[(v+dv)*side+i]:
                                py = y if dv < 0 else y+spacing
                                edges.append(f'M{left+i*spacing:.2f},{py:.2f}h{spacing:.2f}')
            u += count
    if cells:
        plate.parts.append(f'<path fill="{color}" opacity="{.13 if outline else .73}" '
                           f'shape-rendering="crispEdges" d="{"".join(cells)}"/>')
    if edges:
        plate.path(''.join(edges), color, 2.5, 'stroke-linecap="square"')


def _terrain(site, grid, digest, length):
    side = 2*site['radius'] + 1
    left, top, size = 72, 132, 720
    spacing = size/side
    x, y = left+spacing/2, top+spacing/2
    centre = top + size/2
    plate = _Plate(1080, 1020, '局部地形', 'terrain', site, digest,
                   (x, left+size-spacing/2, centre, centre))
    heights = [float(row['elevation']) for row in grid]
    low, high = min(heights), max(heights)
    scale = high-low
    pixels = b''.join(ramp(LAND, (h-low)/scale if scale else .5) for h in heights)
    plate.parts.append(f'<image x="{left}" y="{top}" width="{size}" height="{size}" '
                       f'xlink:href="data:image/png;base64,{png(side, pixels)}"/>')
    ice = [int(r['ice_depth']) > 0 for r in grid]
    wet = [not frozen and bool(int(r['surface_water']) or int(r['ocean_depth']))
           for r, frozen in zip(grid, ice)]
    for mask, kind, label, baseline in [(wet, 'W', '地表水', 536), (ice, 'I', '地表冰', 576)]:
        color = LAYER[kind][1]
        _mask(plate, mask, side, left, top, spacing, color)
        plate.rect(855, baseline-18, 22, 20, color)
        plate.text(898, baseline, label)
    if scale:
        levels = [low+scale*i/8 for i in range(1, 8)]
        lines = ''.join(_contours(heights, side, spacing, x, y, levels))
        plate.path(lines, INK, 1.4, 'opacity=".44"')
    positions = {(int(row['du']), int(row['dv'])): (x+i%side*spacing, y+i//side*spacing)
                 for i, row in enumerate(grid)}
    plate.path(f'M{left},{top}h{size}v{size}h-{size}z', INK, 1)
    strata = {'island': ('R:', '悬岩投影'), 'karst': ('C:', '洞厅投影')}
    if site.get('category') in strata:
        prefix, label = strata[site['category']]
        footprint = [prefix in r['layers'] for r in grid]
        _mask(plate, footprint, side, left, top, spacing, '#654185', outline=True)
        plate.path('M855 688h22v-16h-22z', '#654185', 3)
        plate.text(898, 689, label)
    plate.path(f'M{x},{centre}H{left+size-spacing/2}', PAPER, 5)
    plate.path(f'M{x},{centre}H{left+size-spacing/2}', INK, 3, 'stroke-dasharray="10 7"')
    _camera(plate, site['camera'], positions)
    plate.text(43, centre+9, 'A', 26, anchor='middle', bold=True)
    plate.text(820, centre+9, 'B', 26, anchor='middle', bold=True)
    plate.text(854, 157, '地面高度 / m', 24, bold=True)
    for i in range(128):
        plate.rect(855, 187+2*i, 30, 2.1, '#'+ramp(LAND, 1-i/127 if scale else .5).hex())
    for i in (range(5) if scale else [2]):
        plate.text(901, 194+64*i, f'{high-scale*i/4:.1f}')
    plate.text(855, 483, f'等高距 {scale/8:.2f} m' if scale else '同一高度', 19, MUTED)
    plate.path('M855 611h24', ORANGE, 4)
    plate.parts.append(f'<circle cx="858" cy="611" r="7" fill="{ORANGE}"/>')
    plate.text(898, 618, '机位与朝向' if 'target_du' in site['camera'] else '机位')
    plate.path('M855 653h27', INK, 3, 'stroke-dasharray="8 4"')
    plate.text(898, 660, '剖面线')
    plate.path('M865 799v-62h93m-12 -8l12 8 -12 8M857 787l8 12 8 -12')
    plate.text(974, 743, '+U', 23)
    plate.text(890, 801, '+V', 23)
    plate.text(855, 849, '局部网格方向', 19, MUTED)
    span = site['radius']*site['step']
    for offset, label in [(-span, f'−{span}'), (0, 'ΔU = 0'), (span, f'+{span}')]:
        px, _ = positions[offset, 0]
        plate.path(f'M{px} 852v9')
        plate.text(px, 889, label, 19, anchor='middle')
    plate.text(45, 941, f'{side} × {side} 点    ·    每 {site["step"]} 格采样'
               f'    ·    A–B 横跨 {2*span} 格，基面累计弦长约 {_metres(length)}', 22, bold=True)
    seam = '跨面展开' if len({row['face'] for row in grid}) > 1 else '局部展开'
    plate.text(45, 984, f'{seam}，格距随位置变化。等高线按采样点插值，细窄地形可能漏采。', 20, MUTED)
    return plate.svg()


def _profile(site, row, digest, distances):
    columns = []
    for cell in row:
        runs = list(spans(cell))
        if (not runs or any(hi <= lo or kind not in LAYER for lo, hi, kind in runs)
                or not cell['section'].endswith(f'|{runs[-1][1]}')):
            raise ValueError('invalid voxel section')
        columns.append(runs)
    low = min(runs[0][0] for runs in columns)
    high = max(runs[-1][1] for runs in columns)
    left, right, top, bottom = 115, 1135, 156, 472
    width = (right-left)/len(columns)
    plate = _Plate(1200, 675, 'A–B    地层剖面', 'profile', site, digest,
                   (left+width/2, right-width/2, top, bottom))
    plate.text(44, 131, '径向高度 / m', 20, bold=True)
    plate.text(1156, 131, f'ΔV = 0    ·    基面累计弦长约 {_metres(sum(distances))}', 20, MUTED, 'end')
    plate.rect(left, top, right-left, bottom-top, '#e1e2d9')
    plate.parts.append('<g shape-rendering="crispEdges">')
    for i, runs in enumerate(columns):
        for lo, hi, kind in runs:
            plate.rect(left+i*width, top+(high-hi)*(bottom-top)/(high-low),
                       width, (hi-lo)*(bottom-top)/(high-low), LAYER[kind][1])
    plate.parts.append('</g>')
    divisions = min(5, high-low)
    for i in range(divisions+1):
        h = round(high-(high-low)*i/divisions)
        py = top+(high-h)*(bottom-top)/(high-low)
        plate.path(f'M{left} {py}H{right}', PAPER, 1, 'opacity=".55"')
        plate.text(left-15, py+6, h, 18, MUTED, 'end')
    plate.path(f'M{left} {top}H{right}V{bottom}H{left}z', INK, 1)
    plate.path(f'M{(left+right)/2} {top}V{bottom}', PAPER, 2, 'stroke-dasharray="7 5"')
    plate.text(left, 505, f'A    {row[0]["du"]} 格', 21, bold=True)
    plate.text((left+right)/2, 505, 'ΔU = 0', anchor='middle')
    plate.text(right, 505, f'+{row[-1]["du"]} 格    B', 21, anchor='end', bold=True)
    for i, (label, color) in enumerate([*LAYER.values(), ('未扫描', '#e1e2d9')]):
        plate.rect(left+176*i, 538, 28, 21, color)
        plate.text(left+176*i+42, 556, label)
    near, far = _metres(min(distances)), _metres(max(distances))
    interval = near if near == far else f'{near} 至 {far}'
    plate.text(44, 607, f'{len(row)} 列    ·    每 {site["step"]} 格取一列'
               f'    ·    相邻列基面弦距约 {interval}'
               '    ·    径向逐米扫描', 21, bold=True)
    plate.text(44, 647, '各列等宽展开，横纵比例不同。列间材质未经实测，细洞与薄壁可能落在采样列之间。', 20, MUTED)
    return plate.svg()


def plates(candidate: dict, grid: list[dict], digest: str) -> tuple[str, str]:
    """Return reproducible, self-contained SVG text for rendering and verification."""
    validate_grid(grid, *(candidate[k] for k in ('seed', 'face', 'u', 'v', 'radius', 'step')))
    row = [cell for cell in grid if cell['section']]
    points = [tuple(float(cell[k]) for k in 'xyz') for cell in row]
    distances = [math.dist(a, b) for a, b in zip(points, points[1:])]
    profile = _profile(candidate, row, digest, distances)
    terrain = _terrain(candidate, grid, digest, sum(distances))
    return terrain, profile


def render_maps(directory: Path, candidate: dict, grid: list[dict]) -> None:
    """Write complementary SVGs only after checking their shared source grid."""
    raw = (directory/'terrain.csv').read_bytes()
    with io.TextIOWrapper(io.BytesIO(raw), encoding='utf-8', newline='') as stream:
        if any(a != b for a, b in zip_longest(grid, csv.DictReader(stream, strict=True))):
            raise ValueError('terrain.csv differs from the supplied grid')
    terrain, profile = plates(candidate, grid, hashlib.sha256(raw).hexdigest())
    (directory/'terrain.svg').write_text(terrain, encoding='utf-8')
    (directory/'profile.svg').write_text(profile, encoding='utf-8')
