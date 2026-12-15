#!/usr/bin/env python3
"""Check the fixed Homeworld G4 budgets on archived three-run matrices."""
import argparse
import csv
from decimal import Decimal, DecimalException
from pathlib import Path
from statistics import median
import re
import subprocess

SITES = ('repeat', 'center', 'distance8', 'distance4', 'seam', 'corner', 'pole', 'empty', 'side', 'rain')
BUDGET = {'cpu_frame_p95_ms': '16.7', 'cpu_update_p95_ms': '8', 'cpu_draw_p95_ms': '8',
          'upload_p95_ms': '2', 'gpu_frame_p95_ms': '16.7', 'first_settled_frame': '300'}
GROWTH = {'cpu_frame_p95_ms': '1.05', 'upload_p95_ms': '1.05',
          'estimated_mesh_bytes_peak': '1.10', 'process_peak_rss_bytes': '1.10'}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def site_metrics(site):
    return [key for key in dict.fromkeys([*BUDGET, *GROWTH])
            if site != 'repeat' or key != 'first_settled_frame']


def read_reports(root, site):
    paths = [root / site / f'run{i}.keyvalue' for i in range(1, 4)]
    require(sorted((root / site).rglob('*.keyvalue')) == paths,
            f'{root / site} requires three independent reports')
    reports = []
    for path in paths:
        row = {}
        for line in path.read_text().splitlines():
            key, sep, value = line.partition('=')
            if sep:
                require(key not in row, f'{path} duplicate {key}')
                row[key] = value
        for field, expected in [('window_mode', 'hidden'), ('warmup_frames', '120'), ('sample_frames', '600'),
                                ('gpu_samples', '600'), ('gpu_timer_supported', '1'), ('route_frames', '720')]:
            require(row.get(field) == expected, f'{path} invalid {field}')
        positive = {'gpu_frame_p95_ms', 'instrumented_draw_calls', 'estimated_mesh_bytes_peak',
                    'process_peak_rss_bytes'}
        for field in [*site_metrics(site), 'instrumented_draw_calls']:
            try:
                value = Decimal(row[field])
            except (KeyError, DecimalException) as error:
                raise ValueError(f'{path} missing or invalid {field}') from error
            require(value.is_finite() and value >= 0 and (value > 0 or field not in positive),
                    f'{path} invalid {field}')
        reports.append(row)
    return reports


def check_captures(root):
    with (root / 'captures.tsv').open() as stream:
        rows = list(csv.DictReader(stream, delimiter='\t'))
    keys = {(s, str(i)) for s in SITES if s != 'repeat' for i in range(1, 4)}
    require(len(rows) == len(keys) and {(r['site'], r['run']) for r in rows} == keys,
            f'{root} incomplete screenshots')
    for row in rows:
        admitted = int(row['coverage.cube.admitted'])
        requested = int(row['coverage.cube.requested'])
        require(0 < admitted == min(requested, 625) and int(row['coverage.cube.ready']) == admitted and
                row['coverage.cube.local_terrain_ready'] == 'true' and
                row['coverage.cube.saturated'] == ('true' if requested > admitted else 'false') and
                int(row['render.coverage.main_target_lod_missing_sections']) == 0 and
                0 < int(row['render.coverage.main_drawn_sections']) <= int(row['render.coverage.main_visible_sections']) and
                int(row['render.coverage.main_solid_triangles']) > 0, f'incomplete coverage {row}')


def check_site(base, candidate, site):
    before, after = [read_reports(root, site) for root in (base, candidate)]
    if site != 'repeat':
        require((base / site / 'scene.dsl').read_bytes() == (candidate / site / 'scene.dsl').read_bytes(),
                f'{site} scene changed')
    for key in ('effective_render_distance', 'seed', 'worker_threads_configured'):
        require(len({r[key] for r in before + after}) == 1, f'{site} inconsistent {key}')
    problems = []
    for i, row in enumerate(after, 1):
        for field in ('report_status', 'resource_stability_target', 'queue_capacity_target',
                      'worker_thread_target', 'sync_rebuild_target'):
            if row[field] != 'pass':
                problems.append(f'run{i} {field}')
        for field, limit in [('sync_rebuilds', 0), ('generation_queue_peak', 64), ('mesh_queue_peak', 64),
                             ('sample_queue_full_longest_streak_frames', 0), ('pending_mesh_snapshot_bytes_final', 0)]:
            if not 0 <= int(row[field]) <= limit:
                problems.append(f'run{i} {field}={row[field]}')
        if site == 'repeat':
            start = int(row['estimated_mesh_bytes_repeat_checkpoint'])
            if start <= 0 or abs(int(row['estimated_mesh_bytes_final']) - start) * 100 > start * 5:
                problems.append(f'run{i} repeat growth')
    command = [Path(__file__).with_name('perf-compare.sh'), base / site, candidate / site]
    for metric in site_metrics(site):
        command.extend(['--metric', metric])
        values = [Decimal(row[metric]) for row in after]
        value = median(values)
        if metric in BUDGET and value > Decimal(BUDGET[metric]):
            problems.append(f'{metric}={value} > {BUDGET[metric]}')
        if metric in GROWTH:
            ref = median(Decimal(r[metric]) for r in before)
            if value > ref * Decimal(GROWTH[metric]):
                problems.append(f'{metric}={value} > {ref} × {GROWTH[metric]}')
    # Timing noise affects attribution. Keep the numerical acceptance gate separate.
    comparison = subprocess.run(command, capture_output=True, text=True)
    require(comparison.returncode == 0, f'{site}: {comparison.stderr.strip()}')
    print(comparison.stdout)
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--site', action='append', metavar='NAME',
                        help='check performance only at this site (repeatable). Omit for full G4 with captures.')
    args = parser.parse_args()
    sites = SITES
    try:
        if args.site:
            sites = list(dict.fromkeys(args.site))
            for site in sites:
                require(re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9_-]*', site), f'invalid site name: {site!r}')
            print('Selected sites: performance only. Full G4 capture coverage was not checked.')
        else:
            for root in (args.baseline, args.candidate):
                check_captures(root)
        issues = {site: check_site(args.baseline, args.candidate, site) for site in sites}
    except (OSError, KeyError, TypeError, ValueError, DecimalException, csv.Error) as error:
        parser.error(str(error))
    for site, failures in issues.items():
        print(site, ', '.join(failures) if failures else 'PASS', sep='\t')
    return int(any(issues.values()))


if __name__ == '__main__':
    raise SystemExit(main())
