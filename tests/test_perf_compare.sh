#!/bin/sh
# The comparator exists to stop a delta smaller than run-to-run variation from
# being reported as a result. If it silently changed a verdict, the rule it encodes
# would be worse than absent -- it would look enforced.
#
# Scope: the three verdicts, the budget verdicts, the gate's exit code, and the
# input handling that keeps a missing metric from being compared as zero.
#
# No game run and no display: every input here is a synthetic key/value report built
# from the same keys the harness writes.
set -eu

cd "$(dirname -- "$0")/.."

tool=scripts/perf-compare.sh
scratch=$(mktemp -d)
failures=0

cleanup() {
    rm -rf "$scratch"
}
trap cleanup EXIT INT TERM

fail() {
    printf 'test_perf_compare: %s\n' "$*" >&2
    failures=$((failures + 1))
}

test -r "$tool" || {
    printf 'test_perf_compare: missing %s\n' "$tool" >&2
    exit 2
}

# A report with the metrics the harness writes. `draw` is the value under test.
write_report() {
    path=$1
    draw=$2
    gpu=${3:-5.000}
    {
        printf 'cpu_frame_p95_ms=18.000\n'
        printf 'cpu_update_p95_ms=7.000\n'
        printf 'cpu_draw_p95_ms=%s\n' "$draw"
        printf 'upload_p95_ms=0.400\n'
        printf 'gpu_frame_p95_ms=%s\n' "$gpu"
    } >"$path"
}

# Three baseline runs spanning 0.100 ms on the draw metric: 10.000, 10.050, 10.100.
mkdir -p "$scratch/base"
write_report "$scratch/base/run1.keyvalue" 10.000
write_report "$scratch/base/run2.keyvalue" 10.050
write_report "$scratch/base/run3.keyvalue" 10.100

verdict_for() {
    # $1 candidate dir; prints the whole table
    "$tool" "$scratch/base" "$1" 2>&1
}

# --- a delta inside the spread is noise, not a result -------------------------
mkdir -p "$scratch/noise"
write_report "$scratch/noise/run1.keyvalue" 10.080
if ! verdict_for "$scratch/noise" >"$scratch/noise.out"; then
    fail "the comparator failed on a noise-sized delta"
fi
grep -qE 'cpu_draw_p95_ms +10\.050 +0\.100 +10\.080 +0\.030 +within noise' \
    "$scratch/noise.out" ||
    fail "a delta of 0.030 against a 0.100 spread was not called within noise"

# A delta exactly at the spread is still inside it: the rule is <=, not <, so the
# boundary cannot drift by an epsilon unnoticed.
mkdir -p "$scratch/edge"
write_report "$scratch/edge/run1.keyvalue" 10.150
if ! verdict_for "$scratch/edge" >"$scratch/edge.out"; then
    fail "the comparator failed on a delta equal to the spread"
fi
grep -q 'cpu_draw_p95_ms.*within noise' "$scratch/edge.out" ||
    fail "a delta equal to the baseline spread was not called within noise"

# --- a delta beyond the spread is a regression or an improvement --------------
mkdir -p "$scratch/worse"
write_report "$scratch/worse/run1.keyvalue" 12.000
if ! verdict_for "$scratch/worse" >"$scratch/worse.out"; then
    fail "the comparator failed on a regression"
fi
grep -q 'cpu_draw_p95_ms.*regression' "$scratch/worse.out" ||
    fail "a delta beyond the spread was not called a regression"

mkdir -p "$scratch/better"
write_report "$scratch/better/run1.keyvalue" 9.000
if ! verdict_for "$scratch/better" >"$scratch/better.out"; then
    fail "the comparator failed on an improvement"
fi
grep -q 'cpu_draw_p95_ms.*improvement' "$scratch/better.out" ||
    fail "a drop beyond the spread was not called an improvement"

# --- the gate only fires on a regression, and only when asked ------------------
"$tool" "$scratch/base" "$scratch/better" --fail-on-regression \
    >"$scratch/gate_ok.out" 2>&1 ||
    fail "--fail-on-regression rejected an improvement"

if "$tool" "$scratch/base" "$scratch/worse" --fail-on-regression \
        >"$scratch/gate_bad.out" 2>&1; then
    fail "--fail-on-regression accepted a regression"
fi

if ! "$tool" "$scratch/base" "$scratch/worse" >"$scratch/nogate.out" 2>&1; then
    fail "a regression failed the run without --fail-on-regression"
fi

# --- budgets are judged on the candidate, against the spread ------------------
# 9.000 against a 9.50 budget with a 0.100 spread: plainly under, not borderline.
"$tool" "$scratch/base" "$scratch/better" --budget cpu_draw_p95_ms=9.50 \
    >"$scratch/budget.out" 2>&1
grep -qE 'cpu_draw_p95_ms +9\.50 +9\.000 +under budget' "$scratch/budget.out" ||
    fail "an under-budget candidate was not reported under budget"

# 9.05 is under 9.10 but inside the 0.100 spread of it, so the run has not shown it
# is under: that is the case a plain `<=` comparison would overstate.
mkdir -p "$scratch/nearbudget"
write_report "$scratch/nearbudget/run1.keyvalue" 9.050
"$tool" "$scratch/base" "$scratch/nearbudget" --budget cpu_draw_p95_ms=9.10 \
    >"$scratch/nearbudget.out" 2>&1
grep -q 'inside noise of the limit' "$scratch/nearbudget.out" ||
    fail "a candidate inside the noise band of its budget was called plainly under"

"$tool" "$scratch/base" "$scratch/worse" --budget cpu_draw_p95_ms=8.0 \
    >"$scratch/over.out" 2>&1
grep -q 'over budget' "$scratch/over.out" ||
    fail "an over-budget candidate was not reported over budget"

# --- a single baseline run has no spread, so it cannot judge a delta ----------
mkdir -p "$scratch/one"
write_report "$scratch/one/run1.keyvalue" 10.000
"$tool" "$scratch/one" "$scratch/better" >"$scratch/one.out" 2>&1
grep -q 'single run' "$scratch/one.out" ||
    fail "a one-run baseline judged a delta as if it had a spread"

# --- a metric missing on one side is not compared as zero --------------------
mkdir -p "$scratch/nogpu"
write_report "$scratch/nogpu/run1.keyvalue" 10.000
grep -v '^gpu_frame_p95_ms=' "$scratch/nogpu/run1.keyvalue" >"$scratch/nogpu/tmp"
mv "$scratch/nogpu/tmp" "$scratch/nogpu/run1.keyvalue"
"$tool" "$scratch/base" "$scratch/nogpu" --metric gpu_frame_p95_ms \
    >"$scratch/nogpu.out" 2>&1
grep -q 'not comparable' "$scratch/nogpu.out" ||
    fail "a metric absent from the candidate was compared instead of skipped"

# --- input errors are usage errors, not silent empty reports ------------------
if "$tool" "$scratch/base" "$scratch/empty" >"$scratch/missing.out" 2>&1; then
    fail "a non-existent candidate directory was accepted"
fi
mkdir -p "$scratch/noreports"
if "$tool" "$scratch/base" "$scratch/noreports" >"$scratch/norep.out" 2>&1; then
    fail "a directory holding no perf reports was accepted"
fi
if "$tool" "$scratch/base" >"$scratch/onearg.out" 2>&1; then
    fail "the comparator ran with one directory"
fi

# --- a gate that compared nothing must not report a pass ---------------------
# A mistyped --metric leaves every row not comparable; without this the gate would
# exit 0 having judged nothing, which is the "looks judged" failure it exists to
# prevent.
if "$tool" "$scratch/base" "$scratch/better" --metric cpu_draw_p95_ms_typo \
        --fail-on-regression >"$scratch/nothing.out" 2>&1; then
    fail "a gate that compared no metric reported a pass"
else
    grep -q 'no metric could be compared' "$scratch/nothing.out" ||
        fail "a gate that compared no metric failed for an unrelated reason"
fi

# --- a budget value that is not a number is a usage error --------------------
if "$tool" "$scratch/base" "$scratch/better" --budget cpu_draw_p95_ms=abc \
        >"$scratch/badbudget.out" 2>&1; then
    fail "a non-numeric budget was accepted"
else
    grep -q 'not a number' "$scratch/badbudget.out" ||
        fail "a non-numeric budget failed for an unrelated reason"
fi

# Unmarked historical reports are visible. Keep cross-mode calibration explicit.
mkdir "$scratch/hidden"
write_report "$scratch/hidden/1.keyvalue" 10.0
echo window_mode=hidden >> "$scratch/hidden/1.keyvalue"
"$tool" "$scratch/base" "$scratch/hidden" > "$scratch/modes.out"
grep -q 'calibration only' "$scratch/modes.out" || fail 'missing cross-mode warning'
if "$tool" "$scratch/base" "$scratch/hidden" --fail-on-regression > /dev/null 2>&1; then
    fail 'cross-mode gate accepted'
fi
write_report "$scratch/hidden/2.keyvalue" 10.0
if "$tool" "$scratch/base" "$scratch/hidden" > /dev/null 2>&1; then
    fail 'mixed sample group accepted'
fi

# Distinguish a rejected input (2) from a regression (1) and a pass (0).
expect_status() {
    wanted=$1
    shift
    status=0
    "$tool" "$@" >"$scratch/result" 2>&1 || status=$?
    if [ "$status" != "$wanted" ]; then
        fail "expected status $wanted, got $status for $*"
    fi
}

for malformed in 1e 1.2.3 NaN -Inf; do
    expect_status 2 "$scratch/base" "$scratch/better" --budget "cpu_draw_p95_ms=$malformed"
    mkdir -p "$scratch/bad"
    write_report "$scratch/bad/1.keyvalue" "$malformed"
    expect_status 2 "$scratch/base" "$scratch/bad"
    grep -q '1.keyvalue.*cpu_draw_p95_ms' "$scratch/result" || fail 'missing invalid report context'
done
expect_status 2 "$scratch/base" "$scratch/better" --metric cpu_draw_p95_ms --metric typo --fail-on-regression
expect_status 2 "$scratch/one" "$scratch/better" --fail-on-regression
write_report "$scratch/nogpu/2.keyvalue" 10.000
expect_status 0 "$scratch/base" "$scratch/nogpu" --metric gpu_frame_p95_ms
grep -q 'not comparable.*1/2' "$scratch/result" || fail 'partial metric silently compared'
expect_status 2 "$scratch/base" "$scratch/nogpu" --metric gpu_frame_p95_ms --fail-on-regression

# A stable baseline (repeated identical samples) has a measured spread of zero.
write_report "$scratch/one/2.keyvalue" 10.000
write_report "$scratch/one/3.keyvalue" 10.000
expect_status 1 "$scratch/one" "$scratch/worse" --fail-on-regression
expect_status 0 "$scratch/one" "$scratch/one" --fail-on-regression

# Exact decimals, including scientific notation, must survive until the verdict.
mkdir "$scratch/precise"
write_report "$scratch/precise/1.keyvalue" 2e1
write_report "$scratch/precise/2.keyvalue" 10.1501
write_report "$scratch/precise/3.keyvalue" 9
expect_status 1 "$scratch/base" "$scratch/precise" --fail-on-regression --budget cpu_draw_p95_ms=10.15
grep -q 'cpu_draw_p95_ms.*10.1501.*regression.*11.000' "$scratch/result" || fail 'incorrect median, spread or rounded verdict'
grep -q 'cpu_draw_p95_ms.*over budget' "$scratch/result" || fail 'rounded before checking budget'
for report in "$scratch/precise"/*.keyvalue; do
    printf 'drawXms=1\ndraw.ms=2\n' >>"$report"
done
expect_status 0 "$scratch/precise" "$scratch/precise" --metric draw.ms
grep -q 'draw.ms *2.000' "$scratch/result" || fail 'metric lookup was not literal'
echo 'draw.ms=3' >>"$scratch/precise/1.keyvalue"
expect_status 2 "$scratch/precise" "$scratch/precise" --metric draw.ms

if [ "$failures" -gt 0 ]; then
    printf 'test_perf_compare: %d failure(s)\n' "$failures" >&2
    exit 1
fi
printf 'test_perf_compare: noise, regression, improvement and budget verdicts hold\n'
