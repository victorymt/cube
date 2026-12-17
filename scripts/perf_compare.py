"""Compare scene report medians against the baseline's run-to-run spread."""
import argparse
from decimal import Decimal, DecimalException
import os
from pathlib import Path
import re
from statistics import median

DEFAULTS = ('cpu_frame_p95_ms', 'cpu_update_p95_ms', 'cpu_draw_p95_ms',
            'upload_p95_ms', 'gpu_frame_p95_ms')
REPORT_KEYS = {'perf_version', 'cpu_frame_p95_ms', 'cpu_draw_p95_ms', 'gpu_frame_p95_ms'}
WORKFLOW_DEFAULTS = ('delivery_ms', 'peak_rss_mib')
WORKFLOW_METRICS = {*WORKFLOW_DEFAULTS, 'cpu_total_ms', 'trace_elapsed_ms', 'first_tick_ms', 'post_first_ms'}
WORKFLOW_INPUTS = ('workload', 'binary_sha256', 'scene_sha256', 'chunk_workers', 'simulation_ticks')
ENVIRONMENT = ('render_environment', 'backend', 'framebuffer', 'renderer')


def number(text, context):
    if not re.fullmatch(r'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?', text):
        raise ValueError(f'{context} is not a number: {text!r}')
    return Decimal(text)


def reports(root):
    if not root.is_dir():
        raise ValueError(f'not a directory: {root}')

    def raise_error(error):
        raise error

    # Read each file once, including archived reports with nonstandard names.
    for directory, _, files in os.walk(root, onerror=raise_error):
        for name in sorted(files):
            path = Path(directory) / name
            if not name.endswith('.keyvalue') or path.is_symlink() or not path.is_file():
                continue
            fields = {}
            duplicates = set()
            for line in path.read_text().splitlines():
                key, sep, value = line.partition('=')
                if sep:
                    if key in fields:
                        duplicates.add(key)
                    fields[key] = value
            yield path, fields, duplicates


def read_group(root, metrics):
    samples = {key: [] for key in metrics}
    modes = []
    for path, fields, duplicates in reports(root):
        if 'workflow_version' in fields or fields.get('window_mode') == 'simulate':
            raise ValueError(f'{path}: replay reports require --workflow')
        if REPORT_KEYS.isdisjoint(fields) and path.name != 'scene-perf.keyvalue':
            continue
        for key in duplicates.intersection(metrics | {'window_mode'}):
            raise ValueError(f'{path}: duplicate {key}')
        mode = fields.get('window_mode', 'visible')
        if mode not in ('visible', 'hidden'):
            raise ValueError(f'{path}: invalid window mode {mode!r}')
        modes.append(mode)
        for key in metrics.intersection(fields):
            samples[key].append(number(fields[key], f'{path}: {key}'))
    if not modes:
        raise ValueError(f'no perf reports under {root}')
    if len(set(modes)) != 1:
        raise ValueError(f'mixed window modes under {root}')
    return modes[0], len(modes), samples


def workflow_environment(path, fields, mode):
    env = tuple(fields[k] for k in ENVIRONMENT)
    kind, backend, size, renderer = env
    if mode == 'simulate':
        if env != ('none', 'none', '0x0', 'none'):
            raise ValueError(f'{path}: expected a windowless simulation, got {env}')
    elif (kind != 'hardware' or backend not in ('wayland', 'x11')
          or not re.fullmatch(r'[1-9][0-9]*x[1-9][0-9]*', size)
          or renderer.strip().lower() in ('', 'none', 'unknown')
          or re.search(r'llvmpipe|softpipe|swrast|swiftshader|software', renderer, re.I)):
        raise ValueError(f'{path}: expected a hidden hardware renderer, got {env}')
    return env


def read_workflows(baseline, candidate, metrics):
    """Pair verified replays without making simulation a frame timing mode."""
    inputs = {}
    environments = {}
    runs = {}
    samples = {}
    for mode, root in (('hidden', baseline), ('simulate', candidate)):
        runs[mode] = set()
        samples[mode] = {key: [] for key in metrics}
        expected = {'workflow_version': '1', 'window_mode': mode, 'trace_frames': '1',
                    'parity_ok': 'true', 'status': '0'}
        for path, fields, duplicates in reports(root):
            if duplicates:
                raise ValueError(f'{path}: duplicate {min(duplicates)}')
            if not REPORT_KEYS.isdisjoint(fields) or any(key in fields for key in DEFAULTS):
                raise ValueError(f'{path}: separate frame timing and replay workflow reports')
            for key, value in expected.items():
                if fields.get(key) != value:
                    raise ValueError(f'{path}: expected {key}={value}')
            for key in (*WORKFLOW_INPUTS, *ENVIRONMENT, 'run_id', *metrics):
                if not fields.get(key, '').strip():
                    raise ValueError(f'{path}: missing {key}')
            for key in ('binary_sha256', 'scene_sha256'):
                if not re.fullmatch('[0-9a-f]{64}', fields[key]):
                    raise ValueError(f'{path}: invalid {key}')
            if not re.fullmatch('[1-8]', fields['chunk_workers']):
                raise ValueError(f'{path}: use an explicit chunk_workers count from 1 to 8')
            if not re.fullmatch('[1-9][0-9]*', fields['simulation_ticks']):
                raise ValueError(f'{path}: invalid simulation_ticks')
            for key in WORKFLOW_INPUTS:
                if inputs.setdefault(key, fields[key]) != fields[key]:
                    raise ValueError(f'{path}: mismatched {key}')
            env = workflow_environment(path, fields, mode)
            if environments.setdefault(mode, env) != env:
                raise ValueError(f'{path}: mixed {mode} rendering environments')
            run = fields['run_id']
            if run in runs[mode] or not re.fullmatch('[1-9][0-9]*', run):
                raise ValueError(f'{path}: invalid or duplicate run_id {run!r}')
            runs[mode].add(run)
            for key in metrics:
                value = number(fields[key], f'{path}: {key}')
                if value < 0 or (key in WORKFLOW_DEFAULTS and not value):
                    raise ValueError(f'{path}: invalid {key}')
                samples[mode][key].append(value)
    count = len(runs['hidden'])
    if count < 3 or runs['hidden'] != runs['simulate']:
        raise ValueError('--workflow requires at least three matching run IDs per side')
    print(f'perf-compare: replay workflow only, {inputs["workload"]}, '
          f'{inputs["simulation_ticks"]} ticks, {inputs["chunk_workers"]} chunk workers, '
          f'hidden {" ".join(environments["hidden"])} vs simulate (no rendering)')
    return count, samples['hidden'], samples['simulate']


def display(value):
    # Keep three places for normal reports, retaining finer input precision.
    if not value:
        return '0.000'
    if abs(value.adjusted()) > 30:
        return format(value, 'E')
    return format(value, f'.{max(3, -value.as_tuple().exponent)}f')


def spread(values):
    return max(values) - min(values)


def compare(args):
    metrics = list(dict.fromkeys(args.metric or (WORKFLOW_DEFAULTS if args.workflow else DEFAULTS)))
    if args.workflow:
        if args.fail_on_regression or args.budget:
            raise ValueError('--workflow cannot be used with regression gates or budgets')
        for key in metrics:
            if key not in WORKFLOW_METRICS:
                raise ValueError(f'unsupported replay workflow metric {key!r}')
    budgets = []
    for entry in args.budget:
        key, sep, text = entry.partition('=')
        if not key or not sep:
            raise ValueError(f'--budget requires NAME=VALUE, got {entry!r}')
        budgets.append((key, text, number(text, f'--budget {key}')))
    keys = set(metrics) | {key for key, _, _ in budgets}
    if '' in keys:
        raise ValueError('--metric needs a name')
    if args.workflow:
        count_a, base, candidate = read_workflows(args.baseline, args.candidate, keys)
        count_b = count_a
    else:
        mode_a, count_a, base = read_group(args.baseline, keys)
        mode_b, count_b, candidate = read_group(args.candidate, keys)
        if mode_a != mode_b:
            if args.fail_on_regression:
                raise ValueError('regression gates require matching window modes')
            print(f'perf-compare: calibration only, {mode_a} vs {mode_b} window modes')
    if args.label:
        print(f'perf-compare: {args.label}')
    print(f'perf-compare: baseline  {count_a} report(s) under {args.baseline}')
    print(f'perf-compare: candidate {count_b} report(s) under {args.candidate}')
    if min(count_a, count_b) < 3:
        print('perf-compare: verdicts are tentative with fewer than three runs per side')

    incomplete = {key for key in keys if len(base[key]) != count_a or len(candidate[key]) != count_b}
    print(f'\n{"metric":24} {"baseline":>12} {"spread":>9} {"candidate":>12} {"delta":>10}  '
          f'{"verdict":16} {"cand.spread":>11}  samples (base,cand)')
    regressions = comparisons = 0
    for key in metrics:
        a, b = base[key], candidate[key]
        counts = f'{len(a)}/{count_a},{len(b)}/{count_b}'
        if key in incomplete:
            print(f'{key:24} {"-":>12} {"-":>9} {"-":>12} {"-":>10}  not comparable (missing samples)  {counts}')
            continue
        before, after = median(a), median(b)
        delta = after - before
        if count_a == 1:
            verdict = 'baseline is a single run; no variation to judge against'
        elif abs(delta) <= spread(a):
            verdict = 'within noise'
        elif delta < 0:
            verdict = 'improvement'
        else:
            verdict = 'regression'
            regressions += 1
        comparisons += 1
        print(f'{key:24} {display(before):>12} {display(spread(a)):>9} {display(after):>12} '
              f'{display(delta):>10}  {verdict:16} {display(spread(b)):>11}  {counts}')

    if budgets:
        print(f'\n{"metric":24} {"budget":>12} {"candidate":>12}  verdict')
    for key, text, limit in budgets:
        if key in incomplete:
            print(f'{key:24} {text:>12} {"-":>12}  not measurable (missing samples)')
            continue
        value = median(candidate[key])
        if value > limit:
            verdict = 'over budget'
        elif count_a == 1:
            verdict = 'under budget, unknown baseline variation'
        elif value > limit - spread(base[key]):
            verdict = 'under budget, inside noise of the limit'
        else:
            verdict = 'under budget'
        print(f'{key:24} {text:>12} {display(value):>12}  {verdict}')

    print(f'\nperf-compare: {comparisons} metric(s) compared, {regressions} regression(s)')
    if args.fail_on_regression:
        if not comparisons:
            raise ValueError('no metric could be compared; refusing to report a pass')
        if incomplete:
            raise ValueError('missing samples for ' + ', '.join(sorted(incomplete)))
        if count_a < 2:
            raise ValueError('single baseline run cannot establish variation')
        return int(regressions > 0)
    return 0


def main():
    parser = argparse.ArgumentParser(prog='perf-compare.sh', description=__doc__, allow_abbrev=False,
                                     epilog='Exit codes: 0 report, 1 gated regression, 2 invalid input.')
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--workflow', action='store_true',
                        help='compare hidden hardware vs CPU simulation replay costs only')
    parser.add_argument('--metric', action='append', metavar='NAME', help='compare this metric (repeatable)')
    parser.add_argument('--budget', action='append', default=[], metavar='NAME=VALUE',
                        help='show a candidate budget verdict (repeatable)')
    parser.add_argument('--label', help='print a heading')
    parser.add_argument('--fail-on-regression', action='store_true', help='fail on regression or incomplete input')
    args = parser.parse_args()
    try:
        return compare(args)
    except (ValueError, OSError, DecimalException) as error:
        parser.error(str(error))


if __name__ == '__main__':
    raise SystemExit(main())
