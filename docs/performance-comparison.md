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

The shell entry point uses Python 3 and its standard library. It searches each directory recursively for `scene-perf.keyvalue` and archived `*.keyvalue` files with `perf_version` or a frame or draw p95 field. Keep one workload per directory. Each file represents one process. The table compares medians.

| Option | Effect |
|---|---|
| `--metric NAME` | limit the report to one metric (repeatable) |
| `--budget NAME=VALUE` | show a separate budget verdict (repeatable) |
| `--fail-on-regression` | exit 1 when any metric regresses beyond the noise band |
| `--label TEXT` | print a heading above the table |
| `--workflow` | compare verified hidden hardware and windowless simulation replays |

```sh
scripts/perf-compare.sh \
    docs/performance/homeworld-seam-2026-12-01 \
    .review/candidate --budget cpu_draw_p95_ms=8.0
```

## Replay delivery and memory

Use a separate directory per scene. Run the same binary and DSL in independent
processes and check each pair with `python3 tests/test_simulation_parity.py
<simulate-run> <hidden-run>`. Keep the manifests, logs, traces, parity result
and device readings alongside the measurement directories. Write one
`scene-perf.keyvalue` per successful run. The comparator reads those summaries
and relies on the producer to verify parity before writing them.

```sh
scripts/perf-compare.sh metrics/flight/gpu metrics/flight/cpu --workflow
```

The hidden hardware replay is the baseline. The `--debug-simulate` replay skips
rendering. The default metrics measure runner launch through exit (`delivery_ms`,
excluding queue wait and subsequent validation) and Linux `wait4` peak RSS
(`peak_rss_mib`, the largest process in the reaped tree). `--metric` also
accepts `cpu_total_ms` for user plus system CPU time, `trace_elapsed_ms` from
trace start through stop, `first_tick_ms` through the first active tick and
`post_first_ms` for the remaining trace time. Each requested metric must be
present in every report. Frame timing metrics, budgets and regression gates
are unavailable here. Ordinary comparisons reject workflow reports.

Every `*.keyvalue` in either workflow directory must satisfy these checks.

- Set `workflow_version=1`, `status=0`, `parity_ok=true` and `trace_frames=1`.
  Use matching sets of at least three unique positive integer `run_id` values.
- Keep `workload`, `binary_sha256`, `scene_sha256`, `chunk_workers` and
  `simulation_ticks` identical across all reports. Supply lowercase hexadecimal
  hashes, an explicit worker count from 1 to 8 and a positive active tick count.
- Copy `window_mode`, `render_environment`, `backend`, `framebuffer` and
  `renderer` from each manifest. The baseline requires `hidden`, `hardware`,
  `wayland` or `x11`, a nonzero resolution and the same hardware renderer
  throughout. The candidate requires `simulate`, `none`, `none`, `0x0` and `none`
  in that order.

## What it prints

`baseline` and `candidate` are medians. `spread` and `cand.spread` show the maximum minus the minimum on each side. The verdict compares `delta` (candidate minus baseline) with the baseline spread. `samples` gives the number of reports containing the metric over the total on each side. For example, `3/3,2/3` means one candidate report lacks that metric.

| Verdict | Meaning |
|---|---|
| `within noise` | the delta does not exceed the baseline spread, so nothing is shown |
| `regression` | the candidate is slower by more than the baseline spread |
| `improvement` | the candidate is faster by more than the baseline spread |
| `baseline is a single run; no variation to judge against` | one process proves nothing about noise |
| `not comparable (missing samples)` | at least one report lacks this metric, so the entire row is skipped |

A delta equal to the spread counts as noise. Repeated identical baseline values give a measured spread of zero. A single baseline value gives no estimate of variation. The comparator uses decimal arithmetic before formatting results, including values in scientific notation.

## Budgets

`--budget` judges the candidate against a number and reports `under budget`,
`over budget`, or `under budget, inside noise of the limit`. The last one matters:
a candidate 0.05 ms inside a budget whose spread is 0.15 ms has not shown that it
is inside, and calling it a pass would repeat the mistake the tool exists to stop.

## Exit codes and evidence

| Code | Meaning |
| --- | --- |
| `0` | Report produced. With `--fail-on-regression`, no compared metric regressed. |
| `1` | At least one compared metric regressed with `--fail-on-regression`. Budget verdicts are informational. |
| `2` | Invalid input, including duplicate or malformed requested values. A gate also rejects mismatched modes, a single baseline run and missing samples for any requested metric or budget. |

A quick comparison with fewer than three runs on either side is tentative. Collect at least three independent runs per side for a performance claim. Run `make test-perf-compare` to check the verdicts and exit codes with synthetic reports.
