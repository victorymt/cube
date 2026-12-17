#!/usr/bin/env python3
"""Compare Homeworld generators at one engine-resolved DSL address, offline."""
import argparse
import base64
import csv
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from xml.sax.saxutils import escape
import zlib

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
ELEVATION = ('183e59', '216c78', '719b79', 'c9ba7d', 'cf956b', 'ede7cb', 'ffffff')
SLOPE = ('253b58', '345e8d', '739aab', 'edce7c', 'e78655', 'bd4344')
BEDS = {'Water': '46c6f4', 'Gallery': 'eab169', 'Island': '9c8ced', 'Both': 'f8e2ef', 'Ice': 'bdecee', 'Dry bed': '61928d'}
SECTION = {'A': '162d40', 'R': 'c38c59', 'W': BEDS['Water'], 'I': BEDS['Ice'], 'L': 'ff6439'}


def ramp(stops, value):
    pos = min(1, max(0, value)) * (len(stops) - 1)
    index = min(int(pos), len(stops) - 2)
    lo, hi = (bytes.fromhex(color) for color in stops[index:index+2])
    return bytes(round(a + (b-a)*(pos-index)) for a, b in zip(lo, hi))


def geology(cell):
    layers = cell['layers']
    if 'R' in layers:
        return BEDS['Both' if 'C' in layers else 'Island']
    if 'C' in layers:
        return BEDS['Gallery']
    if int(cell['ice_depth']):
        return BEDS['Ice']
    if int(cell['surface_water']) or int(cell['ocean_depth']):
        return BEDS['Water']
    if cell['landform'] == 'dry_channel':
        return BEDS['Dry bed']
    return SECTION['A']


def png(side, pixels):
    """Embed each raster as one RGB image, keeping the SVG small."""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind+data))

    stride = 3*side
    scanlines = b''.join(b'\0' + pixels[i:i+stride] for i in range(0, len(pixels), stride))
    header = struct.pack('>2I5B', side, side, 8, 2, 0, 0, 0)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(scanlines)) + chunk(b'IEND', b'')
    return base64.b64encode(data).decode('ascii')


def spans(cell):
    parts = cell['section'].split('|')
    for start, end in zip(parts, parts[1:]):
        low, kind = start.split(':')
        yield int(low), int(end.split(':')[0]), kind


def limits(groups):
    elevations = [float(c['elevation']) for row in groups for c in row]
    section = [c['section'] for row in groups for c in row if c['section']]
    y0 = min(int(s.split(':')[0]) for s in section)
    y1 = max(int(s.split('|')[-1]) for s in section)
    return min(elevations), max(elevations), y0, y1 + max(4, round((y1-y0)*.05))


def render(groups, side, step, local_scale):
    centre = groups[0][side*side//2]
    shared = limits(groups)
    height = 104 + 436*len(groups)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
           f'width="1500" height="{height}" viewBox="0 0 1500 {height}" font-family="sans-serif">',
           '<title>Homeworld terrain preview</title>', '<rect width="100%" height="100%" fill="#0d1823"/>']

    def text(x, y, label, size=14, color='afc5d6', anchor='start'):
        svg.append(f'<text x="{x}" y="{y}" fill="#{color}" font-size="{size}" text-anchor="{anchor}">{escape(label)}</text>')

    def rect(x, y, w, h, color):
        svg.append(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" fill="#{color}"/>')

    text(32, 39, 'Homeworld   /   Terrain survey', 25, 'f6eee2')
    spacing = '1 cell' if step == 1 else f'{step} cells'
    text(32, 69, f"Face {centre['face']}    U {centre['u']}    V {centre['v']}     ·     {side} × {side} samples     ·     "
                 f"{spacing} per step     ·     +U right, +V down     ·     dashed line at ΔV = 0")
    text(1468, 39, 'CUBE GRID     /     VARIED', 14, '67d3cc', 'end')
    text(1468, 69, 'Local elevation scales per seed' if local_scale else 'Shared scales across seeds', anchor='end')
    for index, row in enumerate(groups):
        low, high, y0, y1 = limits([row]) if local_scale else shared
        line = [c for c in row if c['section']]
        cell = row[len(row)//2]
        svg.append(f'<g transform="translate(0 {92+index*436})">')
        rect(16, 0, 1468, 420, '132332')
        text(32, 33, f"Seed {cell['seed']}", 21, 'f6eee2')
        text(285, 32, f"Centre   {float(cell['elevation']):.1f} m   /   {cell['ground']}   /   {cell['landform']}   /   "
                      f"{float(cell['grade']):.1%} grid slope   /   {float(cell['slope']):.1%} drainage slope", 15, '9aceca')
        text(1468, 32, f"{sum('C' in c['layers'] for c in row)} columns with galleries     ·     "
                       f"{sum('R' in c['layers'] for c in row)} with islands", anchor='end')
        layers = [('Ground elevation', ELEVATION, f'{low:.0f} m', f'{high:.0f} m',
                   lambda c: ramp(ELEVATION, (float(c['elevation'])-low)/max(.001, high-low))),
                  ('Maximum grid slope', SLOPE, '0%', '≥100%', lambda c: ramp(SLOPE, float(c['grade']))),
                  ('Water and large strata', None, '', '', lambda c: bytes.fromhex(geology(c)))]
        for i, (label, palette, left, right, color) in enumerate(layers):
            x = 32 + 300*i
            text(x, 66, label, 16, 'e3edf6')
            image = png(side, b''.join(color(c) for c in row))
            svg.append(f'<image x="{x}" y="82" width="280" height="280" image-rendering="pixelated" '
                       f'xlink:href="data:image/png;base64,{image}"/>')
            svg.append(f'<path d="M{x} 222h280" stroke="#fff" stroke-dasharray="5 5" opacity=".72"/>')
            svg.append(f'<circle cx="{x+140}" cy="222" r="5" fill="none" stroke="#132332" stroke-width="4"/>')
            svg.append(f'<circle cx="{x+140}" cy="222" r="5" fill="none" stroke="#fff" stroke-width="2"/>')
            if palette:
                for j in range(40):
                    rect(x+7*j, 375, 7, 6, ramp(palette, j/39).hex())
                text(x, 402, left)
                text(x+280, 402, right, anchor='end')
            else:
                for j, (name, fill) in enumerate(BEDS.items()):
                    px, py = x+93*(j%3), 372+21*(j//3)
                    rect(px, py, 10, 10, fill)
                    text(px+15, py+10, name, 13)
        text(992, 66, 'Voxel section   /   radial metres', 16, 'e3edf6')
        text(1468, 66, 'ΔV = 0', anchor='end')
        rect(992, 82, 476, 280, '08121c')
        sy = lambda y: 362 - 280*(y-y0)/(y1-y0)
        width = 476/side
        svg.append('<g shape-rendering="crispEdges">')
        for i, c in enumerate(line):
            x = 992+i*width
            data = f"Face {c['face']}  U {c['u']}  V {c['v']}  |  {float(c['elevation']):.1f} m  {c['ground']}"
            svg.append(f'<g><title>{escape(data)}</title>')
            runs = list(spans(c))
            rect(x, 82, width, sy(runs[0][0])-82, SECTION['A'])
            for start, end, kind in runs:
                if kind != 'A':
                    rect(x, sy(end), width, sy(start)-sy(end), SECTION[kind])
            svg.append('</g>')
        svg.append('</g>')
        for j in range(5):
            y = round(y0 + (y1-y0)*j/4)
            text(980, sy(y)+4, str(y), 13, anchor='end')
            svg.append(f'<path d="M992 {sy(y)}h476" stroke="#fff" opacity=".18"/>')
        svg.append('<path d="M1230 82v280" stroke="#fff" stroke-dasharray="5 5"/>')
        text(992, 383, f"{line[0]['du']} cells")
        text(1230, 383, 'ΔU = 0', anchor='middle')
        text(1468, 383, f"+{line[-1]['du']} cells", anchor='end')
        for j, (name, color) in enumerate([('Solid', SECTION['R']), ('Water', SECTION['W']), ('Ice', SECTION['I']),
                                           ('Air', SECTION['A']), ('Below scan', '08121c')]):
            rect(992+91*j, 394, 12, 12, color)
            text(1009+91*j, 405, name, 13)
        svg.append('</g>')
    return '\n'.join(svg) + '\n</svg>\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scene', type=Path, help='read addresses only, defaults to the first karst fixture')
    parser.add_argument('--index', type=int, help='zero-based address index, default last for a custom scene')
    parser.add_argument('--seed', type=int, action='append', help='repeat for comparison, defaults to 0 and 1234')
    parser.add_argument('--radius', type=int, default=64, help='samples either side of centre, 1..96')
    parser.add_argument('--step', type=int, default=48, help='spacing in face cells, 1..256')
    parser.add_argument('--local-scale', action='store_true', help='scale elevation and section per seed')
    parser.add_argument('--out', type=Path, default=Path('build/terrain-preview'), help='output directory')
    args = parser.parse_args()
    seeds = args.seed or [0, 1234]
    if not 1 <= args.radius <= 96 or not 1 <= args.step <= 256:
        parser.error('radius must be 1..96 and step must be 1..256')
    if len(seeds) > 6 or any(not 0 <= n <= 0xffffffff for n in seeds):
        parser.error('provide up to six unsigned 32-bit seeds')
    scene = args.scene.resolve() if args.scene else HERE/'karst.dsl'
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        grid, svg = Path(work)/'terrain.csv', Path(work)/'terrain.svg'
        env = dict(os.environ, TERRAIN_GRID=str(grid))
        env.setdefault('PROBE_BODY_ID', '0')
        if args.index is not None:
            env['PROBE_ADDRESS_INDEX'] = str(args.index)
        elif not args.scene:
            env.setdefault('PROBE_ADDRESS_INDEX', '0')
        command = ['sh', 'tools/probe/probe.sh', 'run', '@terrain', '--scene', str(scene), '--',
                   str(args.radius), str(args.step), *map(str, seeds)]
        result = subprocess.run(command, cwd=ROOT, env=env)
        if result.returncode:
            raise SystemExit(result.returncode)
        side = 2*args.radius+1
        with grid.open(newline='', encoding='utf8') as stream:
            rows = csv.DictReader(stream)
            groups = [[next(rows) for _ in range(side*side)] for _ in seeds]
            if next(rows, None) or len({g[0]['seed'] for g in groups}) != len(groups):
                parser.error('expected a single grid for each distinct effective seed')
        svg.write_text(render(groups, side, args.step, args.local_scale), encoding='utf8')
        for source in (grid, svg):
            print(source.replace(out/source.name))


if __name__ == '__main__':
    main()
