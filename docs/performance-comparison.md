# Comparing a performance change

A measured difference is not a result until it is larger than the run-to-run
variation of the thing it is being compared against. This page is the rule and the
command that applies it; the dated numbers live in the
[seam record](performance/homeworld-seam-2026-12-01/README.md), not here.

## Window modes

Keep hidden and visible samples in separate directories. Unmarked historical
reports came from visible windows. Each side must contain one mode. Comparing
modes prints a calibration notice because the hidden Wayland path omits
presentation. Both `--fail-on-regression` and the game’s `--perf-baseline`
require matching modes. Keep resolution, renderer, quality, workload and
GPU timing coverage fixed. See [window isolation](debug-dsl.md#window-and-input-isolation).

Use the [hidden hardware baseline](performance/hidden-2026-12-13/README.md)
for unattended runs. Pass a single site directory on each side. The archive
also contains separate experiments. All nine stationary GPU p95 medians
exceeded the visible P4 ranges despite matching main-pass geometry. Keep
presentation and foreground latency checks on the visible baseline.

## The rule

`AGENTS.md` requires three runs and their spread for a performance claim, and says a
delta smaller than the baseline's own variation is not a result. Both halves matter
and both have been violated in this repository's own records:

- A saving was reported as "should have been visible" while the baseline's three
  runs spanned 0.150 ms on that metric. At that resolution the claim could not be
  tested at all.
- Two stage means 0.284 ms apart were described as cancelling each other, when the
  baseline range for those stages was 0.181 ms.

Neither was a measurement mistake. Both were comparisons made in prose, where the
spread had already been forgotten.

## The command

```sh
scripts/perf-compare.sh <baseline-dir> <candidate-dir> [options]
```

Each directory is searched for `*.keyvalue` files that hold a perf metric, so a
single run directory, a profile root with `<label>/run<N>/` beneath it, or a
directory of archived reports all work. Every report on one side is one process
sample, and the side's value is the median of those samples.

| Option | Effect |
|---|---|
| `--metric NAME` | limit the report to one metric (repeatable) |
| `--budget NAME=VALUE` | add a budget column (repeatable) |
| `--fail-on-regression` | exit 1 when any metric regresses beyond the noise band |
| `--label TEXT` | print a heading above the table |

```sh
scripts/perf-compare.sh \
    docs/performance/homeworld-seam-2026-12-01 \
    .review/candidate --budget cpu_draw_p95_ms=8.0
```

## What it prints

`baseline`, `spread`, `candidate`, `delta` and a verdict. The spread is maximum
minus minimum over the baseline samples, which is what a handful of processes
actually supports — not a standard deviation dressed up as one.

| Verdict | Meaning |
|---|---|
| `within noise` | the delta does not exceed the baseline spread, so nothing is shown |
| `regression` | the candidate is slower by more than the baseline spread |
| `improvement` | the candidate is faster by more than the baseline spread |
| `baseline is a single run; no variation to judge against` | one process proves nothing about noise |
| `not comparable (missing on one side)` | a metric absent from one side is skipped, never treated as zero |

A delta equal to the spread counts as noise: the comparison is inclusive, so a
change has to strictly exceed the known variation before it is called anything.
The tests pin that boundary, because shifting it by an epsilon would otherwise go
unnoticed.

## Budgets

`--budget` judges the candidate against a number and reports `under budget`,
`over budget`, or `under budget, inside noise of the limit`. The last one matters:
a candidate 0.05 ms inside a budget whose spread is 0.15 ms has not shown that it
is inside, and calling it a pass would repeat the mistake the tool exists to stop.

## Limits

A gate that could compare nothing refuses to report a pass: a mistyped `--metric`
leaves every row not comparable, and exiting 0 there would look like a clean run.
For the same reason `--budget` requires a number.

The tool compares two sets of reports. It does not decide which scene to run, how
many runs are enough for a given effect size, or whether the metric being measured
is the right one. `make test-perf-compare` covers the verdicts themselves; a run
with fewer than three processes per side is reported as tentative rather than
refused, because a quick look is still useful as long as it says what it is.
