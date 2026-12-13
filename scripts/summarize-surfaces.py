#!/usr/bin/env python3
"""Archive independent surface profiles and pair them with their capture counters."""
import argparse
import csv
from pathlib import Path
import shutil
from statistics import median


COUNTERS = (
    'effective_render_distance', 'first_settled_frame', 'sample_sync_rebuilds',
    'generation_queue_peak', 'mesh_queue_peak', 'sample_generation_queue_full_events',
    'sample_mesh_queue_full_events', 'sample_queue_full_longest_streak_frames',
    'generation_canceled', 'mesh_canceled', 'uploaded_meshes', 'upload_budget_deferrals',
    'process_peak_rss_bytes', 'estimated_mesh_bytes_peak', 'pending_mesh_snapshot_bytes_peak',
    'cpu_frame_p95_ms', 'cpu_update_p95_ms', 'cpu_draw_p95_ms', 'upload_p95_ms',
)
CAPTURE = (
    'world.dimension', 'coverage.cube.active', 'coverage.cube.requested',
    'coverage.cube.admitted', 'coverage.cube.ready', 'coverage.cube.saturated',
    'coverage.cube.local_terrain_ready', 'render.coverage.main_visible_sections',
    'render.coverage.main_drawn_sections', 'render.coverage.main_target_lod_missing_sections',
    'render.coverage.shadow_candidate_sections', 'render.coverage.shadow_visible_sections',
    'render.coverage.shadow_drawn_sections',
)


def fields(path):
    return dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line)


def read_run(run):
    manifest = fields(run / 'manifest.txt')
    perf = fields(run / 'scene-perf.keyvalue')
    captures = sorted((run / 'screenshots').glob('*.txt'))
    if (manifest['ok'] != 'true' or manifest['resolution'] != '1280x720'
            or len(captures) != int(manifest['capture_count']) or not captures
            or perf['warmup_frames'] != '120' or perf['sample_frames'] != '600'):
        raise ValueError(f'{run}: incomplete or incompatible sample')
    mode = perf.get('window_mode', 'visible')
    if mode not in ('visible', 'hidden') or manifest.get('window_mode', 'visible') != mode:
        raise ValueError(f'{run}: inconsistent window mode')
    shot = fields(captures[-1])
    if shot['render.graphics_quality'] != 'Medium' or not captures[-1].with_suffix('.png').is_file():
        raise ValueError(f'{run}: missing image or mismatched quality')
    if shot['coverage.cube.active'] == 'true':
        for key in ('observation_sequence', 'requested', 'admitted', 'saturated'):
            if shot['coverage.cube.' + key] != shot['render.coverage.' + key]:
                raise ValueError(f'{run}: inconsistent coverage {key}')
    return {**{key: shot[key] for key in CAPTURE},
            **{key: perf[key] for key in COUNTERS},
            'gpu_frame_p95_ms': perf.get('gpu_frame_p95_ms', 'NA'),
            'report_status': perf['report_status'], 'revision': manifest['git_head'],
            'window_mode': mode, 'dirty': manifest['git_dirty'], 'renderer': manifest['render_environment']}


def table(path, rows):
    with path.open('x', newline='') as output:
        fields = dict.fromkeys(key for row in rows for key in row)
        writer = csv.DictWriter(output, fieldnames=fields, delimiter='\t', lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--medians-only', action='store_true', help='write only the summary TSV')
    parser.add_argument('archive', type=Path)
    parser.add_argument('roots', type=Path, nargs='+')
    args = parser.parse_args()
    samples, summaries, sources = [], [], {}
    for root in args.roots:
        sites = [root] if (root / 'run1').is_dir() else sorted(p for p in root.iterdir() if p.is_dir())
        for site in sites:
            name = site.name
            if name in sources:
                parser.error(f'duplicate site {name}')
            runs = [site / f'run{i}' for i in range(1, 4)]
            if set(site.glob('run*')) != set(runs):
                parser.error(f'{name}: expected exactly run1, run2 and run3')
            if len({(run / 'scene.dsl').read_bytes() for run in runs}) != 1:
                parser.error(f'{name}: scene changed between samples')
            rows = [read_run(run) for run in runs]
            if len({(row['world.dimension'], row['renderer']) for row in rows}) != 1:
                parser.error(f'{name}: dimension or rendering environment changed')
            sources[name] = runs
            samples.extend(dict(site=name, run=i, **row) for i, row in enumerate(rows, 1))
            if len({row['window_mode'] for row in rows}) != 1:
                parser.error(f'{name}: mixed window modes')
            summary = {'site': name, 'window_mode': rows[0]['window_mode']}
            for key in (*COUNTERS, 'gpu_frame_p95_ms'):
                values = [float(row[key]) for row in rows if row[key] != 'NA']
                # A censored settling time is not a negative latency.
                if key == 'first_settled_frame':
                    summary['unsettled_runs'] = values.count(-1)
                    values = [v for v in values if v >= 0]
                surface_only = key not in ('cpu_frame_p95_ms', 'cpu_update_p95_ms', 'cpu_draw_p95_ms',
                                           'process_peak_rss_bytes', 'gpu_frame_p95_ms')
                complete = len(values) == 3 and not (surface_only and rows[0]['world.dimension'] == 'space')
                fmt = '.3f' if key.endswith('_ms') else '.0f'
                summary[key] = format(median(values), fmt) if complete else 'NA'
                summary[key + '_spread'] = format(max(values) - min(values), fmt) if complete else 'NA'
            if rows[0]['coverage.cube.active'] == 'true':
                for field in ('requested', 'admitted', 'ready'):
                    counts = [int(row['coverage.cube.' + field]) for row in rows]
                    summary[field] = median(counts)
                    summary[field + '_spread'] = max(counts) - min(counts)
            summaries.append(summary)
    if not sources:
        parser.error('no profiles found')
    if args.medians_only:
        table(args.archive, summaries)
        return
    args.archive.mkdir(parents=True)
    for name, runs in sources.items():
        directory = args.archive / name
        directory.mkdir()
        shutil.copyfile(runs[0] / 'scene.dsl', directory / 'scene.dsl')
        for run in runs:
            shutil.copyfile(run / 'scene-perf.keyvalue', directory / (run.name + '.keyvalue'))
    table(args.archive / 'samples.tsv', samples)
    table(args.archive / 'medians.tsv', summaries)


if __name__ == '__main__':
    main()
