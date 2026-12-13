#!/usr/bin/env bash
#
# Compare two sets of scene perf reports and say which differences are real.
#
# The rule this encodes is in AGENTS.md: a delta smaller than the baseline's own
# run-to-run variation is not a result. It gets violated in prose, not on purpose --
# a 0.76 ms saving was once reported as "should have been visible" against a
# baseline whose three runs spanned 0.150 ms, and two stage means 0.284 ms apart
# were quoted as a cancellation when the baseline range was 0.181 ms.
#
# Each side is a directory searched for `scene-perf.keyvalue` files, so it accepts a
# single run dir, a profile root with <label>/run<N>/ beneath it, or any tree that
# holds them. Every report found on one side is one process sample.
#
# Usage:
#   scripts/perf-compare.sh <baseline-dir> <candidate-dir> [options]
#
# Options:
#   --metric NAME          limit to one metric (repeatable; default: the five
#                          headline metrics)
#   --budget NAME=VALUE    add a budget column and a budget verdict (repeatable)
#   --fail-on-regression   exit 1 when any metric regresses beyond its noise band
#   --label TEXT           name printed in the header
#
# Exit codes: 0 report produced, 1 regression with --fail-on-regression,
#             2 usage or input error.
#
# The spread is max minus min over the samples, which is what the reports actually
# support: three processes give three numbers and nothing more. Three runs are the
# documented minimum, so fewer is reported as tentative rather than treated as
# equal evidence.
set -eu

prog=perf-compare

die() {
    printf '%s: %s\n' "$prog" "$*" >&2
    exit 2
}

usage() {
    sed -n '2,/^set -eu/{/^set -eu/d;p}' "$0" | sed 's/^# \{0,1\}//'
}

default_metrics=(
    cpu_frame_p95_ms
    cpu_update_p95_ms
    cpu_draw_p95_ms
    upload_p95_ms
    gpu_frame_p95_ms
)

metrics=()
budgets=()
positionals=()
fail_on_regression=0
label=""

while (($#)); do
    case "$1" in
        --metric)
            [[ -n ${2:-} ]] || die "--metric needs a name"
            metrics+=("$2")
            shift 2
            ;;
        --budget)
            [[ -n ${2:-} ]] || die "--budget needs NAME=VALUE"
            case "$2" in
                *=*) ;;
                *) die "--budget wants NAME=VALUE, got: $2" ;;
            esac
            case "${2#*=}" in
                ''|.|-|+|*[!0-9.eE+-]*)
                    die "--budget value is not a number: ${2#*=}" ;;
            esac
            budgets+=("$2")
            shift 2
            ;;
        --fail-on-regression)
            fail_on_regression=1
            shift
            ;;
        --label)
            [[ -n ${2:-} ]] || die "--label needs text"
            label=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        --)
            shift
            positionals+=("$@")
            break
            ;;
        -*)
            die "unknown option: $1"
            ;;
        *)
            positionals+=("$1")
            shift
            ;;
    esac
done

((${#positionals[@]} == 2)) || {
    usage >&2
    die "expected two directories, got ${#positionals[@]}"
}

baseline_dir=${positionals[0]}
candidate_dir=${positionals[1]}

for dir in "$baseline_dir" "$candidate_dir"; do
    [[ -d $dir ]] || die "not a directory: $dir"
done

if ((${#metrics[@]} == 0)); then
    metrics=("${default_metrics[@]}")
fi

# Report files for one side. Archived records keep their reports under record
# names (`base-seam-1.keyvalue`), while a live run writes `scene-perf.keyvalue`, so
# the extension alone is not enough: a file counts when it actually holds a perf
# metric. Sorted so the output is reproducible.
reports_of()
{
    local candidate
    while IFS= read -r candidate; do
        if grep -qE '^(cpu_frame_p95_ms|cpu_draw_p95_ms|gpu_frame_p95_ms)=' \
                "$candidate" 2>/dev/null; then
            printf '%s\n' "$candidate"
        fi
    done < <(find "$1" -type f -name '*.keyvalue' 2>/dev/null | sort)
}

read_key()
{
    sed -n "s/^$2=//p" "$1" 2>/dev/null | head -n 1
}

# Median of the non-empty arguments; empty output when there is none.
median_of()
{
    local values=()
    local value
    for value in "$@"; do
        [[ -n $value ]] && values+=("$value")
    done
    ((${#values[@]} > 0)) || return 0
    printf '%s\n' "${values[@]}" | sort -n | awk '
        { v[NR] = $1 }
        END {
            if (NR % 2) printf "%.3f", v[(NR + 1) / 2]
            else printf "%.3f", (v[NR / 2] + v[NR / 2 + 1]) / 2
        }'
}

spread_of()
{
    local values=()
    local value
    for value in "$@"; do
        [[ -n $value ]] && values+=("$value")
    done
    ((${#values[@]} > 0)) || return 0
    printf '%s\n' "${values[@]}" | awk '
        NR == 1 { min = max = $1 }
        { if ($1 < min) min = $1; if ($1 > max) max = $1 }
        END { printf "%.3f", max - min }'
}

value_of_budget()
{
    local wanted=$1 entry
    for entry in "${budgets[@]}"; do
        if [[ ${entry%%=*} == "$wanted" ]]; then
            printf '%s' "${entry#*=}"
            return 0
        fi
    done
}

mapfile -t baseline_reports < <(reports_of "$baseline_dir")
mapfile -t candidate_reports < <(reports_of "$candidate_dir")

((${#baseline_reports[@]} > 0)) ||
    die "no perf reports (a *.keyvalue holding cpu_frame_p95_ms) under $baseline_dir"
((${#candidate_reports[@]} > 0)) ||
    die "no perf reports (a *.keyvalue holding cpu_frame_p95_ms) under $candidate_dir"

# Historical reports predate hidden sessions. Never pool both modes into one
# median. Cross-mode output is useful for calibration only.
report_mode() {
    local report mode group=''
    for report in "$@"; do
        mode=$(read_key "$report" window_mode)
        mode=${mode:-visible}
        [[ $mode == hidden || $mode == visible ]] || die "invalid window mode in $report"
        [[ -z $group || $group == "$mode" ]] || die "mixed window modes in one sample group"
        group=$mode
    done
    printf '%s' "$group"
}
baseline_mode=$(report_mode "${baseline_reports[@]}")
candidate_mode=$(report_mode "${candidate_reports[@]}")
if [[ $baseline_mode != "$candidate_mode" ]]; then
    ((fail_on_regression == 0)) || die "regression gates require matching window modes"
    printf 'perf-compare: calibration only, %s vs %s window modes\n' "$baseline_mode" "$candidate_mode"
fi

if [[ -n $label ]]; then
    printf 'perf-compare: %s\n' "$label"
fi
printf 'perf-compare: baseline  %s report(s) under %s\n' \
    "${#baseline_reports[@]}" "$baseline_dir"
printf 'perf-compare: candidate %s report(s) under %s\n' \
    "${#candidate_reports[@]}" "$candidate_dir"
short_sides=""
((${#baseline_reports[@]} < 3)) && short_sides="baseline"
((${#candidate_reports[@]} < 3)) &&
    short_sides="${short_sides:+$short_sides and }candidate"
if [[ -n $short_sides ]]; then
    printf 'perf-compare: note: %s has fewer than the 3 runs AGENTS.md asks for;\n' \
        "$short_sides"
    printf 'perf-compare: note: verdicts below are tentative\n'
fi

printf '\n%-24s %12s %9s %12s %10s  %s\n' \
    metric "baseline" "spread" "candidate" "delta" "verdict"

regressions=0
comparisons=0

for metric in "${metrics[@]}"; do
    baseline_values=()
    for report in "${baseline_reports[@]}"; do
        baseline_values+=("$(read_key "$report" "$metric")")
    done
    candidate_values=()
    for report in "${candidate_reports[@]}"; do
        candidate_values+=("$(read_key "$report" "$metric")")
    done

    baseline_median=$(median_of "${baseline_values[@]}")
    candidate_median=$(median_of "${candidate_values[@]}")
    baseline_spread=$(spread_of "${baseline_values[@]}")

    if [[ -z $baseline_median || -z $candidate_median ]]; then
        printf '%-24s %12s %9s %12s %10s  %s\n' \
            "$metric" "${baseline_median:--}" "${baseline_spread:--}" \
            "${candidate_median:--}" "-" "not comparable (missing on one side)"
        continue
    fi

    delta=$(awk -v a="$baseline_median" -v b="$candidate_median" \
        'BEGIN { printf "%.3f", b - a }')
    comparisons=$((comparisons + 1))

    baseline_samples=0
    for value in "${baseline_values[@]}"; do
        [[ -n $value ]] && baseline_samples=$((baseline_samples + 1))
    done
    if ((baseline_samples < 2)); then
        # One process is one number: there is no variation to measure a delta
        # against, so calling anything real or noise would be invented.
        verdict="baseline is a single run; no variation to judge against"
    else
        verdict=$(awk -v d="$delta" -v noise="$baseline_spread" '
            BEGIN {
                ad = (d < 0) ? -d : d
                if (noise <= 0) { print "no baseline variation"; exit }
                if (ad <= noise) print "within noise"
                else if (d < 0) print "improvement"
                else print "regression"
            }')
    fi

    if [[ $verdict == "regression" ]]; then
        regressions=$((regressions + 1))
    fi

    printf '%-24s %12s %9s %12s %10s  %s\n' \
        "$metric" "$baseline_median" "$baseline_spread" "$candidate_median" \
        "$delta" "$verdict"
done

# Budgets are judged against the candidate, and a candidate inside its budget by
# less than the baseline's own variation has not shown it is inside.
if ((${#budgets[@]} > 0)); then
    printf '\n%-24s %12s %12s  %s\n' metric budget candidate verdict
    for entry in "${budgets[@]}"; do
        budget_metric=${entry%%=*}
        budget_value=${entry#*=}
        candidate_values=()
        for report in "${candidate_reports[@]}"; do
            candidate_values+=("$(read_key "$report" "$budget_metric")")
        done
        candidate_median=$(median_of "${candidate_values[@]}")
        baseline_values=()
        for report in "${baseline_reports[@]}"; do
            baseline_values+=("$(read_key "$report" "$budget_metric")")
        done
        baseline_spread=$(spread_of "${baseline_values[@]}")
        [[ -n $baseline_spread ]] || baseline_spread=0
        if [[ -z $candidate_median ]]; then
            printf '%-24s %12s %12s  %s\n' "$budget_metric" "$budget_value" "-" \
                "not measurable in these reports"
            continue
        fi
        budget_verdict=$(awk -v c="$candidate_median" -v b="$budget_value" \
            -v noise="$baseline_spread" '
            BEGIN {
                if (c > b) { print "over budget"; exit }
                if (c > b - noise) { print "under budget, inside noise of the limit"; exit }
                print "under budget"
            }')
        printf '%-24s %12s %12s  %s\n' "$budget_metric" "$budget_value" \
            "$candidate_median" "$budget_verdict"
    done
fi

printf '\nperf-compare: %d metric(s) compared, %d regression(s)\n' \
    "$comparisons" "$regressions"
if ((${#baseline_reports[@]} < 3 || ${#candidate_reports[@]} < 3)); then
    printf 'perf-compare: these verdicts are tentative; three runs per side is the floor\n'
fi

if ((fail_on_regression)) && ((comparisons == 0)); then
    # A gate that compared nothing has not shown anything, so it must not report a
    # pass: a mistyped --metric would otherwise look like a clean run.
    printf 'perf-compare: no metric could be compared; refusing to report a pass\n' \
        >&2
    exit 2
fi
if ((fail_on_regression)) && ((regressions > 0)); then
    exit 1
fi
