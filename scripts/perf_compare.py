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


def number(text, context):
    if not re.fullmatch(r'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?', text):
        raise ValueError(f'{context} is not a number: {text!r}')
    return Decimal(text)


def read_group(root, metrics):
    if not root.is_dir():
        raise ValueError(f'not a directory: {root}')
    samples = {key: [] for key in metrics}
    modes = []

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
            if REPORT_KEYS.isdisjoint(fields) and name != 'scene-perf.keyvalue':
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
    metrics = list(dict.fromkeys(args.metric or DEFAULTS))
    budgets = []
    for entry in args.budget:
        key, sep, text = entry.partition('=')
        if not key or not sep:
            raise ValueError(f'--budget requires NAME=VALUE, got {entry!r}')
        budgets.append((key, text, number(text, f'--budget {key}')))
    keys = set(metrics) | {key for key, _, _ in budgets}
    if '' in keys:
        raise ValueError('--metric needs a name')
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
